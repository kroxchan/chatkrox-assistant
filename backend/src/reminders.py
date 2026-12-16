"""Reminder store, schedule calculation, and proposal records.

Reminders are operational state (a small JSON file per account) rather than
health-journal content; every fired reminder is also written to the health
journal by the scheduler.
"""
import calendar
import datetime as _dt
import io
import json
import os
import re
import threading
import time as _time

import accounts

REMINDER_ROOT = os.path.join(accounts.STATE_DIR, 'reminders')
_LOCK = threading.RLock()

REPEATS = {'once', 'daily', 'weekdays', 'weekends', 'weekly', 'monthly'}
KINDS = {'medication', 'sleep', 'meal', 'hydration', 'activity', 'appointment', 'other'}
_KIND_ALIASES = {
    'med': 'medication', 'medicine': 'medication', 'drug': 'medication',
    'water': 'hydration', 'drink': 'hydration', 'rest': 'sleep',
    'walk': 'activity', 'exercise': 'activity',
}
_REPEAT_ALIASES = {
    'everyday': 'daily', 'every_day': 'daily', 'workdays': 'weekdays',
    'workday': 'weekdays', 'weekday': 'weekdays', 'weekend': 'weekends',
    'week': 'weekly', 'month': 'monthly', 'one': 'once',
}


def _valid_account(aid):
    return bool(re.fullmatch(r'acct_[0-9a-f]{12}', str(aid or '')))


def _path(aid):
    if not _valid_account(aid):
        raise ValueError('bad_account')
    os.makedirs(REMINDER_ROOT, exist_ok=True)
    return os.path.join(REMINDER_ROOT, f'{aid}.json')


def _empty():
    return {'reminders': [], 'proposals': [], 'consent': {'auto_create_routine_reminders': False}}


def _load(aid):
    path = _path(aid)
    if not os.path.isfile(path):
        return _empty()
    try:
        with io.open(path, encoding='utf-8') as handle:
            data = json.load(handle)
    except (OSError, ValueError):
        return _empty()
    if not isinstance(data, dict):
        return _empty()
    data.setdefault('reminders', [])
    data.setdefault('proposals', [])
    data.setdefault('consent', {}).setdefault('auto_create_routine_reminders', False)
    return data


def _save(aid, data):
    path = _path(aid)
    tmp = path + '.tmp'
    with io.open(tmp, 'w', encoding='utf-8') as handle:
        json.dump(data, handle, ensure_ascii=False, indent=2)
    os.replace(tmp, path)


def _now():
    return _dt.datetime.now()


def _clean_time(value):
    text = str(value or '').strip().replace('：', ':')
    match = re.fullmatch(r'(\d{1,2}):(\d{2})', text)
    if not match:
        return ''
    hour, minute = int(match.group(1)), int(match.group(2))
    if 0 <= hour <= 23 and 0 <= minute <= 59:
        return f'{hour:02d}:{minute:02d}'
    return ''


def _clean_date(value):
    try:
        return _dt.datetime.strptime(str(value), '%Y-%m-%d').date()
    except (TypeError, ValueError):
        return None


def _normalize_repeat(value):
    text = str(value or 'daily').strip().lower()
    return _REPEAT_ALIASES.get(text, text if text in REPEATS else 'daily')


def _normalize_kind(value):
    text = str(value or 'other').strip().lower()
    text = _KIND_ALIASES.get(text, text)
    return text if text in KINDS else 'other'


def _weekdays(value):
    """Store weekday numbers with Sunday=0 ... Saturday=6."""
    out = []
    for item in value or []:
        try:
            number = int(item)
        except (TypeError, ValueError):
            continue
        if 0 <= number <= 6 and number not in out:
            out.append(number)
    return sorted(out)


def _next_fire(rem, after):
    """First occurrence strictly after `after` (local naive datetime)."""
    time_text = _clean_time(rem.get('time'))
    if not time_text:
        return None
    hour, minute = (int(x) for x in time_text.split(':'))
    repeat = _normalize_repeat(rem.get('repeat'))
    start = _clean_date(rem.get('start_date')) or _clean_date(rem.get('created_date')) or after.date()
    end = _clean_date(rem.get('end_date'))
    if start < after.date() or repeat == 'once':
        start = max(start, after.date())
    if end and start > end:
        return None
    if repeat == 'once':
        date = _clean_date(rem.get('date') or rem.get('start_date')) or start
        candidate = _dt.datetime.combine(date, _dt.time(hour, minute))
        return candidate if candidate > after else None

    step_days = 0
    limit = 800
    day = start
    while step_days <= limit:
        if end and day > end:
            return None
        allowed = True
        wd = (day.weekday() + 1) % 7  # Python Monday=0 -> Sunday=0
        if repeat == 'weekdays':
            allowed = wd in (1, 2, 3, 4, 5)
        elif repeat == 'weekends':
            allowed = wd in (0, 6)
        elif repeat == 'weekly':
            allowed = wd in (_weekdays(rem.get('weekdays')) or [wd])
        elif repeat == 'monthly':
            preferred = _clean_date(rem.get('start_date')) or date_or_today(rem)
            if preferred:
                last = calendar.monthrange(day.year, day.month)[1]
                allowed = day.day == min(preferred.day, last)
        candidate = _dt.datetime.combine(day, _dt.time(hour, minute))
        if allowed and candidate > after:
            return candidate
        day += _dt.timedelta(days=1)
        step_days += 1
    return None


def date_or_today(rem):
    value = _clean_date(rem.get('start_date'))
    return value or _now().date()


def _next_ts(rem, after=None):
    nxt = _next_fire(rem, after or _now())
    return int(nxt.timestamp()) if nxt else 0


def _to_iso(ts):
    if not ts:
        return ''
    return _dt.datetime.fromtimestamp(int(ts)).strftime('%Y-%m-%d %H:%M')


def _find_duplicate(data, title, time_text, repeat):
    want = (str(title).strip().lower(), time_text, repeat)
    for item in data.get('reminders', []):
        if (str(item.get('title', '')).strip().lower(), _clean_time(item.get('time')),
                _normalize_repeat(item.get('repeat'))) == want:
            return item
    return None


def load(aid):
    with _LOCK:
        return _load(aid)


def save(aid, data):
    with _LOCK:
        _save(aid, data)


def list_reminders(aid, include_disabled=False):
    data = load(aid)
    items = data.get('reminders', [])
    if not include_disabled:
        items = [r for r in items if r.get('enabled', True)]
    return items


def public_reminder(rem):
    out = dict(rem)
    out['next_fire'] = _to_iso(rem.get('next_fire_at'))
    out['last_fired'] = _to_iso(rem.get('last_fired_at'))
    return out


def public_proposal(prop):
    out = dict(prop)
    out['expires'] = _to_iso(prop.get('expires_at'))
    return out


def create_reminder(aid, title, time, repeat='daily', kind='other', weekdays=None,
                    date=None, reason='', created_by='chat', proposal_id=None,
                    start_date=None, end_date=None):
    """Create (or return the existing identical) reminder. Returns dict."""
    title = str(title or '').strip()[:80]
    time_text = _clean_time(time)
    if not title or not time_text:
        raise ValueError('reminder_title_or_time')
    repeat = _normalize_repeat(repeat)
    kind = _normalize_kind(kind)
    if repeat == 'once' and not (date or start_date):
        raise ValueError('reminder_date_required')
    if repeat == 'weekly' and not _weekdays(weekdays):
        raise ValueError('reminder_weekdays_required')
    now = _now()
    with _LOCK:
        data = _load(aid)
        existing = _find_duplicate(data, title, time_text, repeat)
        if existing:
            if proposal_id:
                for prop in data.get('proposals', []):
                    if prop.get('id') == proposal_id:
                        prop['status'] = 'accepted'
            _save(aid, data)
            return existing
        start = _clean_date(start_date) or _clean_date(date) or now.date()
        if repeat == 'once':
            start = _clean_date(date) or _clean_date(start_date) or now.date()
        rem = {
            'id': 'rem_' + str(int(now.timestamp() * 1000)) + '_' + os.urandom(2).hex(),
            'title': title,
            'kind': kind,
            'time': time_text,
            'repeat': repeat,
            'weekdays': _weekdays(weekdays),
            'date': str(_clean_date(date) or '') if date else '',
            'start_date': str(start),
            'end_date': str(_clean_date(end_date) or '') if end_date else '',
            'enabled': True,
            'created_at': int(_time.time()),
            'created_by': created_by,
            'reason': str(reason or '')[:300],
            'proposal_id': proposal_id or '',
            'last_fired_at': 0,
            'last_result': '',
        }
        rem['next_fire_at'] = _next_ts(rem, now)
        data['reminders'].append(rem)
        if proposal_id:
            for prop in data.get('proposals', []):
                if prop.get('id') == proposal_id:
                    prop['status'] = 'accepted'
        _save(aid, data)
        return rem


def delete_reminder(aid, rid=None, title=None):
    with _LOCK:
        data = _load(aid)
        before = len(data.get('reminders', []))
        if rid:
            data['reminders'] = [r for r in data['reminders'] if r.get('id') != rid]
        elif title:
            key = str(title).strip().lower()
            data['reminders'] = [r for r in data['reminders']
                                 if str(r.get('title', '')).strip().lower() != key]
        else:
            return 0
        removed = before - len(data.get('reminders', []))
        _save(aid, data)
        return removed


def add_proposal(aid, suggestion):
    if not isinstance(suggestion, dict):
        return None
    title = str(suggestion.get('title') or '').strip()[:80]
    time_text = _clean_time(suggestion.get('time'))
    repeat = _normalize_repeat(suggestion.get('repeat') or 'daily')
    if not title or not time_text:
        return None
    if repeat == 'once' and not _clean_date(suggestion.get('date')):
        return None
    if repeat == 'weekly' and not _weekdays(suggestion.get('weekdays')):
        return None
    now = _now()
    with _LOCK:
        data = _load(aid)
        existing = _find_duplicate(data, title, time_text, repeat)
        if existing:
            return None
        for prop in data.get('proposals', []):
            if prop.get('status') == 'proposed' and (
                    str(prop.get('title', '')).lower(), _clean_time(prop.get('time')),
                    _normalize_repeat(prop.get('repeat'))) == (title.lower(), time_text, repeat):
                return prop
        prop = {
            'id': 'prop_' + str(int(now.timestamp() * 1000)) + '_' + os.urandom(2).hex(),
            'title': title,
            'kind': _normalize_kind(suggestion.get('kind')),
            'time': time_text,
            'repeat': repeat,
            'weekdays': _weekdays(suggestion.get('weekdays')),
            'date': str(_clean_date(suggestion.get('date')) or ''),
            'reason': str(suggestion.get('reason') or '')[:300],
            'source': str(suggestion.get('source') or '')[:120],
            'status': 'proposed',
            'created_at': int(_time.time()),
            'expires_at': int((now + _dt.timedelta(days=7)).timestamp()),
        }
        data['proposals'].append(prop)
        _save(aid, data)
        return prop


def set_proposal(aid, pid, status):
    with _LOCK:
        data = _load(aid)
        changed = False
        for prop in data.get('proposals', []):
            if prop.get('id') == pid:
                prop['status'] = status
                changed = True
        _save(aid, data)
        return changed


def accept_proposal(aid, pid):
    """Create a reminder from a proposed suggestion (user confirmed)."""
    with _LOCK:
        data = _load(aid)
        prop = next((p for p in data.get('proposals', []) if p.get('id') == pid), None)
        if not prop:
            return None
    rem = create_reminder(aid, prop.get('title'), prop.get('time'), prop.get('repeat'),
                          prop.get('kind'), prop.get('weekdays'), prop.get('date') or None,
                          prop.get('reason'), created_by='suggestion', proposal_id=pid)
    return rem


def set_consent(aid, auto_routine=False):
    with _LOCK:
        data = _load(aid)
        data.setdefault('consent', {})['auto_create_routine_reminders'] = bool(auto_routine)
        _save(aid, data)


def due_reminders(now=None):
    """Yield (account, reminder) whose next_fire_at is due."""
    now_ts = int((now or _now()).timestamp())
    if not os.path.isdir(REMINDER_ROOT):
        return []
    out = []
    for name in os.listdir(REMINDER_ROOT):
        if not name.endswith('.json'):
            continue
        aid = name[:-5]
        if not _valid_account(aid):
            continue
        try:
            data = _load(aid)
        except Exception:  # noqa: BLE001
            continue
        for rem in data.get('reminders', []):
            if not rem.get('enabled', True):
                continue
            if not rem.get('next_fire_at'):
                rem['next_fire_at'] = _next_ts(rem, now or _now())
                with _LOCK:
                    _save(aid, data)
            if rem.get('next_fire_at') and rem['next_fire_at'] <= now_ts:
                out.append((aid, rem))
    return out


def mark_fired(aid, rid, result='delivered', now=None):
    now = now or _now()
    with _LOCK:
        data = _load(aid)
        for rem in data.get('reminders', []):
            if rem.get('id') != rid:
                continue
            rem['last_fired_at'] = int(now.timestamp())
            rem['last_result'] = result
            if result in ('delivered', 'missed'):
                nxt = _next_fire(rem, now)
                rem['next_fire_at'] = int(nxt.timestamp()) if nxt else 0
                if _normalize_repeat(rem.get('repeat')) == 'once':
                    rem['enabled'] = False
            elif not rem.get('offline_since'):
                rem['offline_since'] = int(now.timestamp())
            _save(aid, data)
            return rem
    return None


def advance_missed(aid, rid, now=None):
    now = now or _now()
    with _LOCK:
        data = _load(aid)
        for rem in data.get('reminders', []):
            if rem.get('id') != rid:
                continue
            rem['last_result'] = 'missed'
            rem['last_fired_at'] = int(now.timestamp())
            nxt = _next_fire(rem, now)
            rem['next_fire_at'] = int(nxt.timestamp()) if nxt else 0
            rem.pop('offline_since', None)
            if _normalize_repeat(rem.get('repeat')) == 'once':
                rem['enabled'] = False
            _save(aid, data)
            return rem
    return None


def cleanup_expired_proposals(now=None):
    now_ts = int((now or _now()).timestamp())
    if not os.path.isdir(REMINDER_ROOT):
        return
    for name in os.listdir(REMINDER_ROOT):
        if not name.endswith('.json'):
            continue
        aid = name[:-5]
        if not _valid_account(aid):
            continue
        with _LOCK:
            data = _load(aid)
            changed = False
            for prop in data.get('proposals', []):
                if prop.get('status') == 'proposed' and prop.get('expires_at', 0) and prop['expires_at'] < now_ts:
                    prop['status'] = 'expired'
                    changed = True
            if changed:
                _save(aid, data)


def next_fire_for_display(rem):
    return _to_iso(rem.get('next_fire_at'))
