"""Background health scheduler: reminder delivery and periodic analysis."""
import asyncio
import datetime as _dt
import json
import os

import accounts
import health_analysis
import health_extract
import health_store
import reminders


def _accounts():
    try:
        with open(accounts.ACCOUNTS, encoding='utf-8') as handle:
            data = json.load(handle)
        return list(data.keys()) if isinstance(data, dict) else []
    except (OSError, ValueError):
        return []


def _health_root():
    return os.path.join(accounts.STATE_DIR, 'health')


def _reminder_text(rem):
    time_text = str(rem.get('time') or '')
    title = str(rem.get('title') or '提醒')
    hour = minute = None
    try:
        hour, minute = (int(x) for x in time_text.split(':'))
    except (TypeError, ValueError, ValueError):
        pass
    if hour is None:
        when = ''
    else:
        if hour < 6:
            period = '凌晨'
        elif hour < 12:
            period = '早上'
        elif hour < 13:
            period = '中午'
        elif hour < 18:
            period = '下午'
        else:
            period = '晚上'
        hour_text = hour
        if hour == 0:
            hour_text = 12
        elif hour > 12:
            hour_text = hour - 12
        when = f'{period}{hour_text}点'
        if minute:
            when += f'{minute}分'
        when += '，'
    return f'{when}{title}。'


async def _deliver_due(now):
    try:
        from device_api import push_reminder_text
    except Exception as exc:  # noqa: BLE001
        print(f'/health push import failed: {type(exc).__name__}', flush=True)
        return
    due = reminders.due_reminders(now)
    for aid, rem in due:
        due_ts = int(rem.get('next_fire_at') or 0)
        now_ts = int(now.timestamp())
        if now_ts - due_ts > 600:
            reminders.advance_missed(aid, rem['id'], now)
            print(f'/health reminder stale skipped account={aid} id={rem["id"]}', flush=True)
            continue
        if rem.get('offline_since') and now_ts - int(rem['offline_since']) < 60:
            continue
        text = _reminder_text(rem)
        try:
            ok = await push_reminder_text(aid, text, title=rem.get('title', ''))
        except Exception as exc:  # noqa: BLE001
            print(f'/health reminder push failed: {type(exc).__name__}', flush=True)
            ok = False
        if ok:
            reminders.mark_fired(aid, rem['id'], 'delivered', now)
            try:
                health_store.add_reminder_fired(aid, now.strftime('%Y-%m-%d'), {
                    'id': rem['id'], 'title': rem.get('title', ''),
                    'time': now.strftime('%H:%M'), 'result': 'delivered',
                })
            except Exception:  # noqa: BLE001
                pass
            print(f'/health reminder delivered account={aid} id={rem["id"]}', flush=True)
        else:
            if rem.get('last_result') != 'offline':
                print(f'/health reminder offline account={aid} id={rem["id"]}', flush=True)
            reminders.mark_fired(aid, rem['id'], 'offline', now)
            if now_ts - due_ts > 600:
                reminders.advance_missed(aid, rem['id'], now)
                print(f'/health reminder missed account={aid} id={rem["id"]}', flush=True)


async def _run_analysis_due(now):
    """Generate daily/weekly/monthly analyses at their scheduled times."""
    try:
        for aid in _accounts():
            date = now.strftime('%Y-%m-%d')
            # end-of-day review of the transcript (catches details missed live)
            if (now.hour, now.minute) >= (22, 0):
                try:
                    await health_extract.review_day(aid, date)
                except Exception:  # noqa: BLE001
                    pass
            # daily at 21:30 for today
            if (now.hour, now.minute) >= (21, 30):
                current = health_store.read_day(aid, date)
                stale = bool((current['meta'].get('analysis_meta') or {}).get('stale'))
                if health_store.day_has_data(current['meta']) and (not current.get('analysis') or stale):
                    await health_analysis.generate_daily(aid, date)
            # weekly: Monday after 00:30 for the previous week
            if now.weekday() == 0 and (now.hour, now.minute) >= (0, 30):
                sunday = now.date() - _dt.timedelta(days=1)
                existing = health_store.read_period(aid, 'weekly', sunday)
                if not existing.get('analysis'):
                    await health_analysis.generate_period(aid, 'weekly', sunday)
            # monthly: 1st after 01:00 for the previous month
            if now.day == 1 and (now.hour, now.minute) >= (1, 0):
                last_month = now.date() - _dt.timedelta(days=1)
                existing = health_store.read_period(aid, 'monthly', last_month)
                if not existing.get('analysis'):
                    await health_analysis.generate_period(aid, 'monthly', last_month)
    except Exception as exc:  # noqa: BLE001
        print(f'/health analysis job failed: {type(exc).__name__}', flush=True)


async def run():
    print('/health scheduler started', flush=True)
    last_analysis_check = 0.0
    while True:
        try:
            now = _dt.datetime.now()
            await _deliver_due(now)
            reminders.cleanup_expired_proposals(now)
            import time as _time
            if _time.monotonic() - last_analysis_check >= 120:
                last_analysis_check = _time.monotonic()
                await _run_analysis_due(now)
        except asyncio.CancelledError:
            raise
        except Exception as exc:  # noqa: BLE001
            print(f'/health scheduler error: {type(exc).__name__}: {exc}', flush=True)
        await asyncio.sleep(20)
