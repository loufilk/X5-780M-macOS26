"""Host-only producer/consumer check using the real firmware reporting code."""
from collections import Counter
from first_failure import diagnose
from results import check, decode


def check_reports(stdout, stderr):
    outputs = stdout.decode('utf8').splitlines()
    stops = stderr.decode('utf8').splitlines()
    check(len(outputs) == len(stops) == 1789, 'firmware report count')
    context = dict(service=1001, parent=1004, epoch=9)
    reasons, mismatches = Counter(), 0
    for line, err in zip(outputs, stops):
        execution, failure = decode(line), decode(err)
        result = diagnose(execution, failure, context)
        check(not result['successful_session'] and not result['hardware_verified'] and
              result['context_checked'], 'bad failure scope')
        reasons[result['reason']] += 1
        for key in ('service', 'parent', 'epoch', 'calls'):
            try:
                diagnose(execution, {**failure, key: failure[key]+1}, context)
            except ValueError:
                mismatches += 1
            else:
                raise ValueError('accepted a mixed failure '+key)
        if result['reason']=='tmr-size':
            check(result['requested_bytes']==32<<20 and result['known_status'] is None,'TMR evidence')
            for invalid in (64<<20, -1, 1<<32, False):
                try:
                    diagnose(execution,dict(failure,requested_bytes=invalid),context)
                except ValueError:
                    continue
                raise ValueError('accepted invalid TMR length')
            continue
        old = {k:v for k,v in failure.items() if k not in (*context, 'calls')}
        legacy = diagnose(execution, old, context, legacy=True)
        check(not legacy['context_checked'] and legacy['known_status'] is None, 'legacy status')
        try:
            diagnose(execution, old, context)
        except ValueError:
            pass
        else:
            raise ValueError('implicit downgrade')
    check(reasons == {'io-error':858, 'reply-size':439, 'timeout':439, 'psp-rejection':20,
                      'validation':31, 'tmr-size':1, 'close-or-provider':1}, 'failure classification')
    print('1789 firmware stops matched,',mismatches,'context mismatches rejected')
