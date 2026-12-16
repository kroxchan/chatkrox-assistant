"""Markdown health journal per account.

Layout under the voice STATE_DIR:

    health/<account>/daily/YYYY-MM-DD.md
    health/<account>/weekly/YYYY-Www.md
    health/<account>/monthly/YYYY-MM.md

The daily file is the source of truth.  Front matter carries the structured
facts (YAML); the body carries the human-readable records and the generated
analysis.  Weekly/monthly files are derived summaries.
"""
import datetime as _dt
import io
import os
import re
import threading

import yaml

import accounts

_HEALTH_ROOT = os.path.join(accounts.STATE_DIR, 'health')
_LOCK = threading.RLock()

_ANALYSIS_RE = re.compile(r'(?ms)^##\s*分析\s*$\n?')


def _valid_account(aid):
    return bool(re.fullmatch(r'acct_[0-9a-f]{12}', str(aid or '')))


def _account_dir(aid):
    if not _valid_account(aid):
        raise ValueError('bad_account')
    path = os.path.join(_HEALTH_ROOT, aid)
    os.makedirs(os.path.join(path, 'daily'), exist_ok=True)
    os.makedirs(os.path.join(path, 'weekly'), exist_ok=True)
    os.makedirs(os.path.join(path, 'monthly'), exist_ok=True)
    return path


def _clean_date(text):
    try:
        return _dt.datetime.strptime(str(text), '%Y-%m-%d').date()
    except (TypeError, ValueError):
        return _dt.date.today()


def today_str():
    return _dt.date.today().strftime('%Y-%m-%d')


def week_key(date):
    """ISO week key, e.g. 2026-W51."""
    return date.strftime('%G-W%V')


def week_start(date):
    return date - _dt.timedelta(days=date.weekday())


def month_key(date):
    return date.strftime('%Y-%m')


def _day_path(aid, date):
    return os.path.join(_account_dir(aid), 'daily', f'{date}.md')


def _week_path(aid, key):
    return os.path.join(_account_dir(aid), 'weekly', f'{key}.md')


def _month_path(aid, key):
    return os.path.join(_account_dir(aid), 'monthly', f'{key}.md')


# ------------------------------------------------------------------ markdown
def _split_markdown(raw):
    """Return (meta, analysis_text). Tolerates an absent front matter block."""
    text = str(raw or '')
    meta = {}
    body = text
    if text.startswith('---'):
        parts = text.split('---', 2)
        if len(parts) == 3:
            try:
                loaded = yaml.safe_load(parts[1] or '') or {}
                if isinstance(loaded, dict):
                    meta = loaded
            except Exception:  # noqa: BLE001
                meta = {}
            body = parts[2]
    match = _ANALYSIS_RE.search(body)
    if match:
        analysis = body[match.end():].strip()
    else:
        analysis = ''
    return meta, analysis


def _dump_front(meta):
    return '---\n' + yaml.safe_dump(meta, allow_unicode=True, sort_keys=False).strip() + '\n---\n'


def _clean_time(value):
    text = str(value or '').strip()
    match = re.fullmatch(r'(\d{1,2})[:：](\d{2})', text)
    if not match:
        return text[:8]
    hour, minute = int(match.group(1)), int(match.group(2))
    if 0 <= hour <= 23 and 0 <= minute <= 59:
        return f'{hour:02d}:{minute:02d}'
    return text[:8]


def _str(value, limit=120):
    return str(value or '').strip()[:limit]


def _num(value, limit=1000000):
    try:
        number = float(value)
    except (TypeError, ValueError):
        return None
    if number != number:  # NaN
        return None
    return max(-limit, min(limit, number))


def _int(value, low=1, high=5):
    number = _num(value)
    if number is None:
        return None
    return max(low, min(high, int(round(number))))


def empty_meta(date):
    return {
        'schema': 1,
        'date': date,
        'sleep': {},
        'meds': [],
        'symptoms': [],
        'activity': {},
        'blood_pressure': {},
        'blood_glucose': {},
        'weight': {},
        'notes': [],
        'reminders_fired': [],
    }


def _ensure_lists(meta):
    for key in ('meds', 'symptoms', 'notes', 'reminders_fired'):
        if not isinstance(meta.get(key), list):
            meta[key] = []
    for key in ('sleep', 'activity', 'blood_pressure', 'blood_glucose', 'weight'):
        if not isinstance(meta.get(key), dict):
            meta[key] = {}
    return meta


def normalize_meta(meta, date=''):
    base = empty_meta(str(date or meta.get('date') or today_str()))
    base.update(meta or {})
    base['schema'] = 1
    base['date'] = str(date or base.get('date') or today_str())
    _ensure_lists(base)
    if base.get('mood') in ('', None):
        base.pop('mood', None)
    else:
        value = _int(base.get('mood'))
        if value is None:
            base.pop('mood', None)
        else:
            base['mood'] = value
    if base.get('appetite') in ('', None):
        base.pop('appetite', None)
    else:
        value = _int(base.get('appetite'))
        if value is None:
            base.pop('appetite', None)
        else:
            base['appetite'] = value
    return base


# ------------------------------------------------------------------ read/write
def read_day(aid, date):
    date = str(_clean_date(date))
    path = _day_path(aid, date)
    if not os.path.isfile(path):
        return {'date': date, 'meta': empty_meta(date), 'analysis': '', 'exists': False}
    try:
        raw = io.open(path, encoding='utf-8').read()
    except OSError:
        return {'date': date, 'meta': empty_meta(date), 'analysis': '', 'exists': False}
    meta, analysis = _split_markdown(raw)
    meta = normalize_meta(meta, date)
    analysis = analysis.strip()
    if analysis in ('（今天的分析还没有生成）', '（分析还没有生成）'):
        analysis = ''
    return {'date': date, 'meta': meta, 'analysis': analysis, 'exists': True}


def _write_atomic(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + '.tmp'
    with io.open(tmp, 'w', encoding='utf-8') as handle:
        handle.write(text)
    os.replace(tmp, path)


def _render_bullets(meta):
    lines = []
    sleep = meta.get('sleep') or {}
    if sleep:
        bits = []
        if sleep.get('hours') not in (None, ''):
            bits.append(f"睡眠 {sleep.get('hours')} 小时")
        if sleep.get('quality') not in (None, ''):
            bits.append(f"质量 {sleep.get('quality')}/5")
        if sleep.get('wakeups') not in (None, ''):
            bits.append(f"醒 {sleep.get('wakeups')} 次")
        if sleep.get('bed_time'):
            bits.append(f"{sleep.get('bed_time')} 入睡")
        if sleep.get('wake_time'):
            bits.append(f"{sleep.get('wake_time')} 起")
        if bits:
            lines.append('- ' + '，'.join(bits))
    for item in meta.get('meds') or []:
        bits = [item.get('name') or '药物']
        if item.get('dose'):
            bits.append(item.get('dose'))
        status = item.get('status')
        label = {'taken': '已服用', 'missed': '漏服', 'skipped': '未服用',
                 'unknown': '不确定'}.get(status, status or '')
        if item.get('time'):
            bits.insert(0, item.get('time'))
        if label:
            bits.append(label)
        if item.get('note'):
            bits.append(item.get('note'))
        lines.append('- ' + ' '.join(str(x) for x in bits if x))
    for item in meta.get('symptoms') or []:
        bits = [item.get('name') or '不适']
        if item.get('severity') not in (None, ''):
            bits.append(f"程度 {item.get('severity')}/5")
        if item.get('time'):
            bits.insert(0, item.get('time'))
        if item.get('note'):
            bits.append(item.get('note'))
        lines.append('- ' + ' '.join(str(x) for x in bits if x))
    if meta.get('mood') is not None:
        lines.append(f"- 心情 {meta.get('mood')}/5")
    if meta.get('appetite') is not None:
        lines.append(f"- 胃口 {meta.get('appetite')}/5")
    activity = meta.get('activity') or {}
    if activity:
        bits = []
        if activity.get('steps') not in (None, ''):
            bits.append(f"步数 {activity.get('steps')}")
        if activity.get('minutes') not in (None, ''):
            bits.append(f"活动 {activity.get('minutes')} 分钟")
        if bits:
            lines.append('- ' + '，'.join(bits))
    bp = meta.get('blood_pressure') or {}
    if bp.get('systolic') or bp.get('diastolic'):
        lines.append(f"- 血压 {bp.get('systolic', '?')}/{bp.get('diastolic', '?')}"
                     + (f"（{bp.get('time')}）" if bp.get('time') else ''))
    glucose = meta.get('blood_glucose') or {}
    if glucose.get('mmol_l') not in (None, ''):
        lines.append(f"- 血糖 {glucose.get('mmol_l')} mmol/L")
    weight = meta.get('weight') or {}
    if weight.get('kg') not in (None, ''):
        lines.append(f"- 体重 {weight.get('kg')} kg")
    for item in meta.get('notes') or []:
        text = item.get('text') if isinstance(item, dict) else item
        if text:
            when = item.get('time') if isinstance(item, dict) else ''
            lines.append('- ' + (f'{when} ' if when else '') + str(text))
    for item in meta.get('reminders_fired') or []:
        bits = [item.get('title') or '提醒']
        if item.get('time'):
            bits.insert(0, item.get('time'))
        if item.get('result') and item.get('result') != 'delivered':
            bits.append({'offline': '未送达', 'missed': '未送达'}.get(item.get('result'), item.get('result')))
        lines.append('- 提醒 ' + ' '.join(str(x) for x in bits))
    return lines


def write_day(aid, date, meta, analysis=None):
    date = str(_clean_date(date))
    meta = normalize_meta(meta, date)
    if analysis is not None:
        text = str(analysis).strip()
    else:
        old = read_day(aid, date)
        text = old.get('analysis', '')
    bullet_lines = _render_bullets(meta)
    body = f'# {date}\n\n## 记录\n\n' + ('\n'.join(bullet_lines) if bullet_lines else '（暂无记录）')
    body += '\n\n## 分析\n\n' + (text or '（今天的分析还没有生成）') + '\n'
    content = _dump_front(meta) + '\n' + body
    with _LOCK:
        _write_atomic(_day_path(aid, date), content)


def update_day(aid, date, mutator):
    """Atomically load-modify-write a day. mutator(meta) -> None."""
    date = str(_clean_date(date))
    with _LOCK:
        current = read_day(aid, date)
        meta = current['meta']
        analysis = current['analysis']
        mutator(meta)
        meta = normalize_meta(meta, date)
        if isinstance(meta.get('analysis_meta'), dict):
            meta['analysis_meta']['stale'] = True
        write_day(aid, date, meta, analysis)
    return meta


# ------------------------------------------------------------------ event merge
def _merge_sleep(meta, event):
    sleep = meta.setdefault('sleep', {})
    hours = _num(event.get('hours'), 48)
    if hours is not None:
        sleep['hours'] = round(hours, 2)
    quality = _int(event.get('quality') or event.get('score'))
    if quality is not None:
        sleep['quality'] = quality
    wakeups = _num(event.get('wakeups'))
    if wakeups is not None:
        sleep['wakeups'] = max(0, min(50, int(wakeups)))
    for key in ('bed_time', 'wake_time'):
        value = _clean_time(event.get(key))
        if value:
            sleep[key] = value


def _merge_med(meta, event):
    name = _str(event.get('name'))
    if not name:
        return
    item = {
        'name': name,
        'dose': _str(event.get('dose'), 40),
        'time': _clean_time(event.get('time')),
        'status': _str(event.get('status') or 'unknown', 12),
        'note': _str(event.get('note'), 200),
    }
    meds = meta.setdefault('meds', [])
    for existing in meds:
        if existing.get('name') == item['name'] and existing.get('time') == item['time']:
            existing.update({k: v for k, v in item.items() if v not in ('', None)})
            return
    meds.append(item)


def _merge_symptom(meta, event):
    name = _str(event.get('name') or event.get('symptom'))
    if not name:
        return
    item = {
        'name': name,
        'severity': _int(event.get('severity')),
        'time': _clean_time(event.get('time')),
        'note': _str(event.get('note'), 200),
    }
    if item['severity'] is None:
        item.pop('severity')
    symptoms = meta.setdefault('symptoms', [])
    for existing in symptoms:
        if existing.get('name') == item['name'] and existing.get('time') == item['time']:
            existing.update({k: v for k, v in item.items() if v not in ('', None)})
            return
    symptoms.append(item)


def _merge_dict(meta, key, event, fields):
    target = meta.setdefault(key, {})
    for field in fields:
        value = _num(event.get(field))
        if value is not None:
            target[field] = round(value, 2) if field in ('kg', 'mmol_l') else int(round(value))
    when = _clean_time(event.get('time'))
    if when:
        target['time'] = when


def apply_event(meta, event, default_date):
    """Merge one extracted event into meta; returns the date it belongs to."""
    if not isinstance(event, dict):
        return default_date
    kind = str(event.get('type') or '').lower()
    date = str(event.get('date') or default_date)[:10]
    if kind in ('med', 'medication', 'medicine', 'drug'):
        _merge_med(meta, event)
    elif kind in ('sleep', 'sleep_hours'):
        _merge_sleep(meta, event)
    elif kind in ('symptom', 'symptoms', 'complaint'):
        _merge_symptom(meta, event)
    elif kind == 'mood':
        value = _int(event.get('value') if event.get('value') is not None else event.get('score'))
        if value is not None:
            meta['mood'] = value
    elif kind == 'appetite':
        value = _int(event.get('value') if event.get('value') is not None else event.get('score'))
        if value is not None:
            meta['appetite'] = value
    elif kind == 'activity':
        _merge_dict(meta, 'activity', event, ('steps', 'minutes'))
    elif kind in ('blood_pressure', 'bp'):
        _merge_dict(meta, 'blood_pressure', event, ('systolic', 'diastolic'))
    elif kind in ('blood_glucose', 'glucose'):
        _merge_dict(meta, 'blood_glucose', event, ('mmol_l',))
    elif kind == 'weight':
        _merge_dict(meta, 'weight', event, ('kg',))
    elif kind in ('note', 'other', 'event'):
        text = _str(event.get('text') or event.get('note') or event.get('quote'), 400)
        if text:
            note = {'text': text, 'time': _clean_time(event.get('time'))}
            notes = meta.setdefault('notes', [])
            if not any((n.get('text') if isinstance(n, dict) else n) == text for n in notes):
                notes.append({k: v for k, v in note.items() if v})
    else:
        text = _str(event.get('text') or event.get('note'), 400)
        if text:
            meta.setdefault('notes', []).append({'text': text})
    return date


def merge_events(aid, events, default_date=None):
    """Apply extracted events to their daily files; skips invalid entries."""
    default_date = str(_clean_date(default_date or today_str()))
    by_day = {}
    for event in events or []:
        if not isinstance(event, dict):
            continue
        date = str(event.get('date') or default_date)[:10]
        if not re.fullmatch(r'\d{4}-\d{2}-\d{2}', date):
            date = default_date
        by_day.setdefault(date, []).append(event)
    changed = []
    for date, day_events in by_day.items():
        def mutate(meta, _events=day_events, _date=date):
            for event in _events:
                apply_event(meta, event, _date)
        update_day(aid, date, mutate)
        changed.append(date)
    return changed


def add_reminder_fired(aid, date, record):
    update_day(aid, date, lambda meta: meta.setdefault('reminders_fired', []).append(dict(record)))


# ------------------------------------------------------------------ analysis helpers
def set_analysis(aid, date, text, meta_extra=None):
    date = str(_clean_date(date))
    with _LOCK:
        current = read_day(aid, date)
        meta = current['meta']
        if meta_extra:
            meta.update(meta_extra)
        write_day(aid, date, meta, str(text or '').strip())


def read_period(aid, period, date):
    """period: weekly | monthly. Returns dict with analysis + meta."""
    date = _clean_date(date)
    if period == 'weekly':
        key = week_key(date)
        path = _week_path(aid, key)
    elif period == 'monthly':
        key = month_key(date)
        path = _month_path(aid, key)
    else:
        return {'key': '', 'meta': {}, 'analysis': '', 'exists': False}
    if not os.path.isfile(path):
        return {'key': key, 'meta': {}, 'analysis': '', 'exists': False}
    raw = io.open(path, encoding='utf-8').read()
    meta, analysis = _split_markdown(raw)
    if analysis.strip() in ('（分析还没有生成）', '（今天的分析还没有生成）'):
        analysis = ''
    return {'key': key, 'meta': meta, 'analysis': analysis, 'exists': True}


def write_period(aid, period, key, meta, analysis):
    if period == 'weekly':
        path = _week_path(aid, key)
    elif period == 'monthly':
        path = _month_path(aid, key)
    else:
        raise ValueError('bad_period')
    meta = dict(meta or {})
    meta.setdefault('schema', 1)
    meta.setdefault('period', key)
    body = f'# {key}\n\n## 分析\n\n' + (str(analysis or '').strip() or '（分析还没有生成）') + '\n'
    with _LOCK:
        _write_atomic(path, _dump_front(meta) + '\n' + body)


def dates_in_week(date):
    date = _clean_date(date)
    start = week_start(date)
    return [start + _dt.timedelta(days=i) for i in range(7)]


def dates_in_month(date):
    date = _clean_date(date)
    first = date.replace(day=1)
    if first.month == 12:
        nxt = first.replace(year=first.year + 1, month=1)
    else:
        nxt = first.replace(month=first.month + 1)
    out = []
    cur = first
    while cur < nxt:
        out.append(cur)
        cur += _dt.timedelta(days=1)
    return out


def day_has_data(meta):
    meta = meta or {}
    return bool(meta.get('meds') or meta.get('symptoms') or meta.get('sleep') or
                meta.get('activity') or meta.get('blood_pressure') or
                meta.get('blood_glucose') or meta.get('weight') or
                meta.get('notes') or meta.get('mood') is not None or
                meta.get('appetite') is not None)


def flatten_events(meta):
    """Timeline entries for the health page, sorted by time when present."""
    meta = normalize_meta(meta or {})
    out = []
    sleep = meta.get('sleep') or {}
    if sleep:
        bits = []
        if sleep.get('hours') not in (None, ''):
            bits.append(f"睡眠 {sleep.get('hours')} 小时")
        if sleep.get('quality') not in (None, ''):
            bits.append(f"质量 {sleep.get('quality')}/5")
        if sleep.get('wakeups') not in (None, ''):
            bits.append(f"醒 {sleep.get('wakeups')} 次")
        out.append({'type': 'sleep', 'time': '', 'text': '，'.join(bits) or '睡眠记录'})
    for item in meta.get('meds') or []:
        status = {'taken': '已服用', 'missed': '漏服', 'skipped': '未服用',
                  'unknown': '不确定'}.get(item.get('status'), item.get('status') or '')
        text = ' '.join(str(x) for x in (item.get('name'), item.get('dose'), status, item.get('note')) if x)
        out.append({'type': 'medication', 'time': item.get('time') or '', 'text': text})
    for item in meta.get('symptoms') or []:
        text = item.get('name') or '不适'
        if item.get('severity'):
            text += f"（程度 {item.get('severity')}/5）"
        if item.get('note'):
            text += f"：{item.get('note')}"
        out.append({'type': 'symptom', 'time': item.get('time') or '', 'text': text})
    if meta.get('mood') is not None:
        out.append({'type': 'mood', 'time': '', 'text': f"心情 {meta.get('mood')}/5"})
    if meta.get('appetite') is not None:
        out.append({'type': 'appetite', 'time': '', 'text': f"胃口 {meta.get('appetite')}/5"})
    activity = meta.get('activity') or {}
    if activity:
        bits = []
        if activity.get('steps') not in (None, ''):
            bits.append(f"步数 {activity.get('steps')}")
        if activity.get('minutes') not in (None, ''):
            bits.append(f"活动 {activity.get('minutes')} 分钟")
        if bits:
            out.append({'type': 'activity', 'time': '', 'text': '，'.join(bits)})
    bp = meta.get('blood_pressure') or {}
    if bp.get('systolic') or bp.get('diastolic'):
        out.append({'type': 'blood_pressure', 'time': bp.get('time') or '',
                    'text': f"血压 {bp.get('systolic', '?')}/{bp.get('diastolic', '?')}"})
    glucose = meta.get('blood_glucose') or {}
    if glucose.get('mmol_l') not in (None, ''):
        out.append({'type': 'blood_glucose', 'time': glucose.get('time') or '',
                    'text': f"血糖 {glucose.get('mmol_l')} mmol/L"})
    weight = meta.get('weight') or {}
    if weight.get('kg') not in (None, ''):
        out.append({'type': 'weight', 'time': weight.get('time') or '',
                    'text': f"体重 {weight.get('kg')} kg"})
    for item in meta.get('notes') or []:
        text = item.get('text') if isinstance(item, dict) else item
        if text:
            out.append({'type': 'note', 'time': item.get('time') if isinstance(item, dict) else '',
                        'text': str(text)})
    for item in meta.get('reminders_fired') or []:
        out.append({'type': 'reminder', 'time': item.get('time') or '',
                    'text': f"提醒 {item.get('title') or ''}"})
    out.sort(key=lambda x: (x.get('time') or '99:99'))
    return out


def compute_trends(aid, days=7, end_date=None):
    end = _clean_date(end_date or today_str())
    days = max(1, min(31, int(days)))
    rows = []
    for offset in range(days - 1, -1, -1):
        date = end - _dt.timedelta(days=offset)
        current = read_day(aid, str(date))['meta']
        sleep = current.get('sleep') or {}
        meds = current.get('meds') or []
        taken = sum(1 for m in meds if m.get('status') == 'taken')
        rows.append({
            'date': str(date),
            'sleep_hours': sleep.get('hours'),
            'sleep_quality': sleep.get('quality'),
            'meds_taken': taken,
            'meds_total': len(meds),
            'symptoms': len(current.get('symptoms') or []),
            'mood': current.get('mood'),
            'activity_steps': (current.get('activity') or {}).get('steps'),
        })
    return rows
