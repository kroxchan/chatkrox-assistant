"""Read-only health journal API.

Account comes from the query string for GET and from JSON for POST, matching
the rest of the browser API. All routes sit behind the existing bearer
middleware (the /health exact path remains the health check).
"""
import datetime as _dt
import json
import re

from aiohttp import web

import accounts
import health_analysis
import health_store
import reminders
from voice_ws import json_utf8


def _known_account(aid):
    if not re.fullmatch(r'acct_[0-9a-f]{12}', str(aid or '')):
        return False
    try:
        return aid in (accounts._load_json(accounts.ACCOUNTS, {}) or {})
    except Exception:  # noqa: BLE001
        return False


def _account_from_query(request):
    aid = str(request.query.get('account') or '').strip()
    if not _known_account(aid):
        return None
    return aid


def _day_payload(aid, date):
    current = health_store.read_day(aid, date)
    meta = current['meta']
    return {
        'account': aid,
        'date': date,
        'has_data': health_store.day_has_data(meta),
        'data': meta,
        'events': health_store.flatten_events(meta),
        'analysis': current.get('analysis') or '',
        'analysis_meta': meta.get('analysis_meta') or {},
    }


async def health_day_handler(request):
    aid = _account_from_query(request)
    if not aid:
        return web.json_response({'error': 'account_required'}, status=400)
    date = str(request.query.get('date') or health_store.today_str())
    if not re.fullmatch(r'\d{4}-\d{2}-\d{2}', date):
        return web.json_response({'error': 'bad_date'}, status=400)
    current = health_store.read_day(aid, date)
    stale = bool((current['meta'].get('analysis_meta') or {}).get('stale'))
    if health_store.day_has_data(current['meta']) and (not current.get('analysis') or stale):
        try:
            await health_analysis.generate_daily(aid, date)
        except Exception as exc:  # noqa: BLE001
            print(f'/health day analysis failed: {type(exc).__name__}', flush=True)
    return json_utf8(_day_payload(aid, date))


async def health_today_handler(request):
    aid = _account_from_query(request)
    if not aid:
        return web.json_response({'error': 'account_required'}, status=400)
    date = health_store.today_str()
    current = health_store.read_day(aid, date)
    stale = bool((current['meta'].get('analysis_meta') or {}).get('stale'))
    if health_store.day_has_data(current['meta']) and (not current.get('analysis') or stale):
        try:
            await health_analysis.generate_daily(aid, date)
        except Exception as exc:  # noqa: BLE001
            print(f'/health today analysis failed: {type(exc).__name__}', flush=True)
    return json_utf8(_day_payload(aid, date))


def _date_from_week_param(week_text):
    match = re.fullmatch(r'(\d{4})-W(\d{1,2})', str(week_text or ''))
    if not match:
        return None
    try:
        return _dt.date.fromisocalendar(int(match.group(1)), int(match.group(2)), 1)
    except (TypeError, ValueError):
        return None


async def health_weekly_handler(request):
    aid = _account_from_query(request)
    if not aid:
        return web.json_response({'error': 'account_required'}, status=400)
    date = _date_from_week_param(request.query.get('week')) or \
        health_store._clean_date(request.query.get('date') or health_store.today_str())
    key = health_store.week_key(date)
    dates = health_store.dates_in_week(date)
    existing = health_store.read_period(aid, 'weekly', date)
    if not existing.get('analysis'):
        try:
            await health_analysis.generate_period(aid, 'weekly', date)
        except Exception as exc:  # noqa: BLE001
            print(f'/health weekly analysis failed: {type(exc).__name__}', flush=True)
    current = health_store.read_period(aid, 'weekly', date)
    return json_utf8({
        'account': aid,
        'week': key,
        'from': str(dates[0]),
        'to': str(dates[-1]),
        'analysis': current.get('analysis') or '',
        'meta': current.get('meta') or {},
    })


async def health_monthly_handler(request):
    aid = _account_from_query(request)
    if not aid:
        return web.json_response({'error': 'account_required'}, status=400)
    month = str(request.query.get('month') or '')
    date = None
    if re.fullmatch(r'\d{4}-\d{2}', month):
        try:
            date = _dt.datetime.strptime(month + '-01', '%Y-%m-%d').date()
        except ValueError:
            date = None
    if date is None:
        raw_date = request.query.get('date') or health_store.today_str()
        date = health_store._clean_date(raw_date)
    key = health_store.month_key(date)
    dates = health_store.dates_in_month(date)
    existing = health_store.read_period(aid, 'monthly', date)
    if not existing.get('analysis'):
        try:
            await health_analysis.generate_period(aid, 'monthly', date)
        except Exception as exc:  # noqa: BLE001
            print(f'/health monthly analysis failed: {type(exc).__name__}', flush=True)
    current = health_store.read_period(aid, 'monthly', date)
    return json_utf8({
        'account': aid,
        'month': key,
        'from': str(dates[0]),
        'to': str(dates[-1]),
        'analysis': current.get('analysis') or '',
        'meta': current.get('meta') or {},
    })


async def health_trends_handler(request):
    aid = _account_from_query(request)
    if not aid:
        return web.json_response({'error': 'account_required'}, status=400)
    try:
        days = int(request.query.get('days') or '7')
    except ValueError:
        days = 7
    return json_utf8({
        'account': aid,
        'days': health_store.compute_trends(aid, days, request.query.get('end') or None),
    })


def _reminder_payload(aid):
    data = reminders.load(aid)
    out = {
        'account': aid,
        'reminders': [reminders.public_reminder(r) for r in data.get('reminders', [])
                      if r.get('enabled', True)],
        'proposals': [reminders.public_proposal(p) for p in data.get('proposals', [])
                      if p.get('status') == 'proposed'],
        'consent': data.get('consent') or {},
    }
    return out


async def health_reminders_handler(request):
    aid = _account_from_query(request)
    if not aid:
        return web.json_response({'error': 'account_required'}, status=400)
    return json_utf8(_reminder_payload(aid))


async def health_reminder_delete_handler(request):
    try:
        payload = await request.json()
    except Exception:  # noqa: BLE001
        return web.json_response({'error': 'bad_json'}, status=400)
    aid = str(payload.get('account') or '').strip()
    rid = str(payload.get('id') or '').strip()
    if not _known_account(aid) or not rid:
        return web.json_response({'error': 'account_or_id_required'}, status=400)
    removed = reminders.delete_reminder(aid, rid=rid)
    out = _reminder_payload(aid)
    out['removed'] = removed
    out['ok'] = True
    return json_utf8(out)


async def health_proposal_decide_handler(request):
    """Optional helper for the page's confirm button; chat confirm also works."""
    try:
        payload = await request.json()
    except Exception:  # noqa: BLE001
        return web.json_response({'error': 'bad_json'}, status=400)
    aid = str(payload.get('account') or '').strip()
    pid = str(payload.get('id') or '').strip()
    decision = str(payload.get('decision') or '').strip().lower()
    if not _known_account(aid) or not pid or decision not in ('accept', 'dismiss'):
        return web.json_response({'error': 'bad_request'}, status=400)
    if decision == 'accept':
        reminders.accept_proposal(aid, pid)
    else:
        reminders.set_proposal(aid, pid, 'dismissed')
    out = _reminder_payload(aid)
    out['ok'] = True
    return json_utf8(out)
