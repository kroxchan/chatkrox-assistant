"""Background health-note extraction from chat turns.

Runs after a voice turn has been committed; never blocks the spoken reply.
Only the user's own statements are extracted into the daily Markdown journal.
"""
import asyncio
import datetime as _dt
import io
import json
import os
import re
import sqlite3

from openai import AsyncOpenAI

import accounts
import health_store

_TASKS = set()
_KW = re.compile(
    r'药|吃药|服药|降压|降糖|睡|失眠|熬夜|午睡|醒|头疼|头痛|头晕|疼|痛|血压|血糖|心率|心跳|'
    r'胃口|吃饭|食欲|心情|焦虑|抑郁|咳嗽|发烧|发热|感冒|便秘|拉肚子|恶心|乏力|累|医院|复诊|'
    r'体检|体重|运动|散步|走路|胸闷|气短|喘|不舒服|难受|过敏|血糖|血脂|打针|输液'
)
_HEALTH_TYPES = {'medication', 'sleep', 'symptom', 'mood', 'appetite', 'activity',
                 'blood_pressure', 'blood_glucose', 'weight', 'note'}


def looks_health_related(text):
    return bool(_KW.search(text or ''))


def _extract_json_object(raw):
    text = str(raw or '').strip()
    if text.startswith('```'):
        text = re.sub(r'^```[a-zA-Z]*\s*', '', text)
        text = re.sub(r'\s*```$', '', text)
    try:
        return json.loads(text)
    except ValueError:
        pass
    start, end = text.find('{'), text.rfind('}')
    if start != -1 and end > start:
        try:
            return json.loads(text[start:end + 1])
        except ValueError:
            return {}
    return {}


def _prompt(account, user_text, assistant_text, when, tools_used=None):
    system = (
        '你是 Chatkrox 的健康记录整理器。只提取“用户本人”在这段对话里明确说出的健康事实，'
        '不要推断、不要补全、不要记录助手说的内容。输出严格 JSON，不要 Markdown。\n'
        '格式：{"events":[{"type":"...", ...}]}\n'
        '允许的 type：\n'
        '- medication: {name, dose, time:"HH:MM" 可省, status:"taken|missed|skipped|unknown", note}\n'
        '- sleep: {hours, quality 1-5 可省, wakeups 可省, bed_time, wake_time}\n'
        '- symptom: {name, severity 1-5 可省, time, note}\n'
        '- mood: {value 1-5}\n'
        '- appetite: {value 1-5}\n'
        '- activity: {steps, minutes, time}\n'
        '- blood_pressure: {systolic, diastolic, time}\n'
        '- blood_glucose: {mmol_l, time}\n'
        '- weight: {kg, time}\n'
        '- note: {text, time}\n'
        '每个事件可带 "date":"YYYY-MM-DD"（仅当用户明确说昨天/某天等且能确定日期时）。'
        '没说时间就省略 time。没有健康信息就返回 {"events":[]}。'
        '不要输出任何解释文字。'
        '如果用户只是要求设置/查看/取消提醒（例如“每天早上八点提醒我吃降压药”），不要把提醒内容记成今天已经服药；只有明确说已经吃了/吃了才记 medication。'
        'medication 的 status 必须能从用户原话判断；判断不了就不要输出这条。'
    )
    user = f'当前时间：{when}\n\n用户说：{user_text}'
    if assistant_text:
        user += f'\n\n助手刚才回复（仅供理解上下文，不要把助手的话当作用户事实）：{assistant_text}'
    if tools_used:
        user += f'\n\n本轮触发的工具：{", ".join([str(x) for x in tools_used[:5]])}'
    return [{'role': 'system', 'content': system}, {'role': 'user', 'content': user}]


async def _call_model(deepseek_key, model, messages):
    client = AsyncOpenAI(api_key=deepseek_key, base_url='https://api.deepseek.com', timeout=25)
    try:
        response = await client.chat.completions.create(
            model=model, messages=messages, max_tokens=700,
            response_format={'type': 'json_object'},
        )
    except Exception:
        response = await client.chat.completions.create(
            model=model, messages=messages, max_tokens=700)
    return str(response.choices[0].message.content or '')


def _clean_events(raw_events, default_date):
    out = []
    if not isinstance(raw_events, list):
        return out
    for event in raw_events[:12]:
        if not isinstance(event, dict):
            continue
        kind = str(event.get('type') or '').lower()
        if kind == 'med':
            kind = 'medication'
        if kind == 'bp':
            kind = 'blood_pressure'
        if kind in ('glucose', 'blood_sugar'):
            kind = 'blood_glucose'
        if kind not in _HEALTH_TYPES:
            continue
        if kind == 'medication':
            status = str(event.get('status') or '').lower()
            if status not in ('taken', 'missed', 'skipped'):
                continue
        clean = dict(event)
        clean['type'] = kind
        date = str(clean.get('date') or default_date)[:10]
        if not re.fullmatch(r'\d{4}-\d{2}-\d{2}', date):
            date = default_date
        clean['date'] = date
        out.append(clean)
    return out


async def extract_events(account, user_text, assistant_text='', current=None, tools_used=None):
    """Run one extraction call and merge the result into the journal."""
    if not account:
        return []
    current = current or _dt.datetime.now()
    user_text = str(user_text or '').strip()[:3000]
    assistant_text = str(assistant_text or '').strip()[:2000]
    try:
        import voice_ws
        deepseek_key, _ = voice_ws.resolve_account_keys(account)
    except Exception:  # noqa: BLE001
        return []
    if not deepseek_key or not user_text:
        return []
    model = os.getenv('HEALTH_EXTRACT_MODEL') or os.getenv('DEEPSEEK_MEMORY_MODEL') or 'deepseek-chat'
    when = current.strftime('%Y-%m-%d %H:%M')
    try:
        raw = await _call_model(deepseek_key, model, _prompt(account, user_text, assistant_text, when, tools_used))
    except Exception as exc:  # noqa: BLE001
        print(f'/health extract llm failed: {type(exc).__name__}', flush=True)
        return []
    data = _extract_json_object(raw)
    events = _clean_events(data.get('events') if isinstance(data, dict) else [], current.strftime('%Y-%m-%d'))
    if events:
        try:
            health_store.merge_events(account, events, current.strftime('%Y-%m-%d'))
        except Exception as exc:  # noqa: BLE001
            print(f'/health extract store failed: {type(exc).__name__}', flush=True)
            return []
    print(f'/health extract account={account} events={len(events)}', flush=True)
    return events


def _review_marker(account, date):
    return os.path.join(accounts.STATE_DIR, 'health', account, '.reviewed-' + str(date))


async def review_day(account, date):
    """One end-of-day review pass over the account's transcript for a date."""
    if not account:
        return 0
    marker = _review_marker(account, date)
    if os.path.isfile(marker):
        return 0
    try:
        start = _dt.datetime.strptime(str(date), '%Y-%m-%d')
    except ValueError:
        return 0
    start_ts = int(start.timestamp())
    end_ts = int((start + _dt.timedelta(days=1)).timestamp())
    lines = []
    try:
        conn = sqlite3.connect(accounts.HISTORY_DB, timeout=10)
        rows = conn.execute(
            'SELECT content FROM messages WHERE account=? AND role=? AND ts>=? AND ts<? ORDER BY id',
            (account, 'user', start_ts, end_ts)).fetchall()
        conn.close()
        lines = [str(r[0]).strip() for r in rows if str(r[0]).strip()]
    except Exception:  # noqa: BLE001
        return 0
    try:
        os.makedirs(os.path.dirname(marker), exist_ok=True)
        io.open(marker, 'w', encoding='utf-8').write(str(int(_dt.datetime.now().timestamp())))
    except OSError:
        pass
    if not lines:
        return 0
    combined = '\n'.join(lines)[:6000]
    current = start.replace(hour=23, minute=59)
    events = await extract_events(account, combined, '', current=current, tools_used=['review'])
    print(f'/health review account={account} date={date} user_lines={len(lines)} events={len(events)}', flush=True)
    return len(events)


async def _safe_extract(account, user_text, assistant_text, tools_used=None):
    try:
        await extract_events(account, user_text, assistant_text, None, tools_used)
    except Exception as exc:  # noqa: BLE001
        print(f'/health extract task failed: {type(exc).__name__}', flush=True)


def schedule_extraction(account, user_text, assistant_text='', tools_used=None):
    """Fire-and-forget hook called from voice_ws._commit_turn."""
    if not account or not user_text or not looks_health_related(user_text):
        return
    try:
        loop = asyncio.get_running_loop()
    except RuntimeError:
        return
    task = loop.create_task(_safe_extract(account, user_text, assistant_text, tools_used))
    _TASKS.add(task)
    task.add_done_callback(_TASKS.discard)
