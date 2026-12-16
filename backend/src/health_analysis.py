"""Daily / weekly / monthly health analysis generation.

The analysis is written into the Markdown journal alongside the raw records.
All numbers must come from the journal; the model only writes the prose.
The same call may propose low-risk reminders, which are stored separately as
"proposals" and only become active after the user confirms in chat.
"""
import asyncio
import datetime as _dt
import io
import json
import os
import re

from openai import AsyncOpenAI

import health_store
import reminders

_LOCKS = {}


def _lock_for(key):
    lock = _LOCKS.get(key)
    if lock is None:
        lock = asyncio.Lock()
        _LOCKS[key] = lock
    return lock


def _extract_json(raw):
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


async def _call(account, messages, max_tokens=900):
    import voice_ws
    deepseek_key, _ = voice_ws.resolve_account_keys(account)
    if not deepseek_key:
        raise RuntimeError('deepseek_key_missing')
    model = os.getenv('HEALTH_ANALYSIS_MODEL') or os.getenv('DEEPSEEK_MEMORY_MODEL') or 'deepseek-chat'
    client = AsyncOpenAI(api_key=deepseek_key, base_url='https://api.deepseek.com', timeout=45)
    try:
        response = await client.chat.completions.create(
            model=model, messages=messages, max_tokens=max_tokens,
            response_format={'type': 'json_object'},
        )
    except Exception:
        response = await client.chat.completions.create(
            model=model, messages=messages, max_tokens=max_tokens)
    raw = str(response.choices[0].message.content or '')
    return _extract_json(raw), model


def _day_brief(meta):
    meta = meta or {}
    return {
        'date': meta.get('date'),
        'sleep': meta.get('sleep') or {},
        'meds': meta.get('meds') or [],
        'symptoms': meta.get('symptoms') or [],
        'mood': meta.get('mood'),
        'appetite': meta.get('appetite'),
        'activity': meta.get('activity') or {},
        'blood_pressure': meta.get('blood_pressure') or {},
        'blood_glucose': meta.get('blood_glucose') or {},
        'weight': meta.get('weight') or {},
        'notes': meta.get('notes') or [],
    }


def _stats(account, dates):
    days = []
    meds_taken = meds_total = 0
    symptom_counts = {}
    sleeps = []
    for date in dates:
        meta = health_store.read_day(account, str(date))['meta']
        if not health_store.day_has_data(meta):
            continue
        brief = _day_brief(meta)
        days.append(brief)
        for med in brief['meds']:
            meds_total += 1
            if med.get('status') == 'taken':
                meds_taken += 1
        for symptom in brief['symptoms']:
            name = symptom.get('name') or '不适'
            symptom_counts[name] = symptom_counts.get(name, 0) + 1
        hours = (brief.get('sleep') or {}).get('hours')
        if isinstance(hours, (int, float)):
            sleeps.append(hours)
    return {
        'days_with_data': len(days),
        'sleep_avg_hours': round(sum(sleeps) / len(sleeps), 2) if sleeps else None,
        'meds_taken': meds_taken,
        'meds_total': meds_total,
        'symptom_counts': symptom_counts,
        'days': days,
    }


def _daily_prompt(account, date):
    day = health_store.read_day(account, date)
    if not health_store.day_has_data(day['meta']):
        return None
    recent = []
    base = health_store._clean_date(date)
    for offset in range(1, 4):
        prev = str(base - _dt.timedelta(days=offset))
        prev_day = health_store.read_day(account, prev)
        if health_store.day_has_data(prev_day['meta']):
            recent.append(_day_brief(prev_day['meta']))
    system = (
        '你是 Chatkrox 的健康日记助手。根据下面的长期/当天记录写一段给本人看的日分析。规则：\n'
        '1. 用第二人称“你”，口语，2–4 句；不要提“家属/照护者”。\n'
        '2. 数字只能来自给出的记录，不能补全或编造；没有记录就说今天没有记录。\n'
        '3. 只做低风险日常建议（作息、喝水、活动、按时吃药）；不要诊断，不要调整药量；'
        '持续或严重不适就建议去医院看看。\n'
        '4. 输出严格 JSON：{"analysis_md":"...", "suggestions":[]}。\n'
        '5. suggestions 仅在记录支持一个可定时的日常提醒时才给，格式：'
        '{"text":"给本人的建议","reminder":{"title":"提醒标题","kind":"medication|sleep|meal|hydration|activity|appointment|other",'
        '"time":"HH:MM","repeat":"once|daily|weekdays|weekends|weekly|monthly",'
        '"weekdays":[0-6],"date":"YYYY-MM-DD","reason":"为什么建议"}}；没有就空数组。'
        '吃药相关提醒必须来自用户明确说过的药名和时间，不能自行发明。'
    )
    user = json.dumps({
        'date': date,
        'today': _day_brief(day['meta']),
        'recent_days': recent,
    }, ensure_ascii=False)
    return [{'role': 'system', 'content': system}, {'role': 'user', 'content': user}]


def _period_prompt(account, period, date):
    date = health_store._clean_date(date)
    if period == 'weekly':
        dates = health_store.dates_in_week(date)
        start, end = dates[0], dates[-1]
        prev_end = start - _dt.timedelta(days=1)
        prev_start = prev_end - _dt.timedelta(days=6)
        label = '周分析'
    elif period == 'monthly':
        dates = health_store.dates_in_month(date)
        start, end = dates[0], dates[-1]
        first = date.replace(day=1)
        prev_end = first - _dt.timedelta(days=1)
        prev_start = prev_end.replace(day=1)
        label = '月分析'
    else:
        return None
    current = _stats(account, dates)
    if not current['days_with_data']:
        return None
    previous = _stats(account, [prev_start + _dt.timedelta(days=i)
                                for i in range((prev_end - prev_start).days + 1)])
    system = (
        f'你是 Chatkrox 的健康日记助手。根据下面的记录写一段给本人看的{label}。规则：\n'
        '1. 用第二人称“你”，口语，3–6 句；不要提“家属/照护者”。\n'
        '2. 数字必须来自数据，不能编；没有数据就直说。\n'
        '3. 重点是睡眠、用药、症状、心情/活动的趋势和反复出现的问题；'
        '只做低风险日常建议；不要诊断，不要调整药量；持续或严重不适建议去医院。\n'
        '4. 输出严格 JSON：{"analysis_md":"...", "suggestions":[]}。建议和提醒的格式同日报；'
        '没有合适提醒就返回空数组。'
    )
    user = json.dumps({
        'period': period, 'from': str(start), 'to': str(end),
        'current': current, 'previous': previous,
    }, ensure_ascii=False)
    return [{'role': 'system', 'content': system}, {'role': 'user', 'content': user}]


def _store_suggestions(account, data, source):
    for suggestion in (data.get('suggestions') or [])[:5]:
        if not isinstance(suggestion, dict):
            continue
        reminder = suggestion.get('reminder')
        if not isinstance(reminder, dict):
            continue
        item = dict(reminder)
        item.setdefault('reason', suggestion.get('text') or '')
        item['source'] = source
        try:
            reminders.add_proposal(account, item)
        except Exception as exc:  # noqa: BLE001
            print(f'/health proposal failed: {type(exc).__name__}', flush=True)


async def generate_daily(account, date, force=False):
    date = str(date)
    lock = _lock_for(f'{account}:daily:{date}')
    async with lock:
        current = health_store.read_day(account, date)
        if not health_store.day_has_data(current['meta']):
            return ''
        stale = bool((current.get('meta') or {}).get('analysis_meta', {}).get('stale'))
        if current.get('analysis') and not force and not stale:
            return current['analysis']
        prompt = _daily_prompt(account, date)
        if not prompt:
            return ''
        try:
            data, model = await _call(account, prompt)
        except Exception as exc:  # noqa: BLE001
            print(f'/health daily analysis failed: {type(exc).__name__}', flush=True)
            return ''
        text = str(data.get('analysis_md') or data.get('analysis') or '').strip()
        if not text:
            return ''
        meta = current['meta']
        meta['analysis_meta'] = {
            'generated_at': _dt.datetime.now().strftime('%Y-%m-%d %H:%M:%S'),
            'model': model,
            'based_on': [date],
            'stale': False,
        }
        health_store.write_day(account, date, meta, text)
        _store_suggestions(account, data, f'daily/{date}.md')
        print(f'/health daily analysis account={account} date={date} chars={len(text)}', flush=True)
        return text


async def generate_period(account, period, date, force=False):
    date = health_store._clean_date(date)
    period = 'weekly' if period == 'weekly' else 'monthly'
    if period == 'weekly':
        key = health_store.week_key(date)
        dates = health_store.dates_in_week(date)
    else:
        key = health_store.month_key(date)
        dates = health_store.dates_in_month(date)
    lock = _lock_for(f'{account}:{period}:{key}')
    async with lock:
        current = health_store.read_period(account, period, date)
        if current.get('analysis') and not force:
            return current['analysis']
        prompt = _period_prompt(account, period, date)
        if not prompt:
            return ''
        try:
            data, model = await _call(account, prompt)
        except Exception as exc:  # noqa: BLE001
            print(f'/health {period} analysis failed: {type(exc).__name__}', flush=True)
            return ''
        text = str(data.get('analysis_md') or data.get('analysis') or '').strip()
        if not text:
            return ''
        meta = {
            'schema': 1,
            'period': key,
            'from': str(dates[0]),
            'to': str(dates[-1]),
            'generated_at': _dt.datetime.now().strftime('%Y-%m-%d %H:%M:%S'),
            'model': model,
        }
        health_store.write_period(account, period, key, meta, text)
        _store_suggestions(account, data, f'{period}/{key}.md')
        print(f'/health {period} analysis account={account} key={key} chars={len(text)}', flush=True)
        return text
