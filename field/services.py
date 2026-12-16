"""Public HTTPS front doors only. No credentials, cookies, proxies or redirects."""
import argparse
import datetime
import email.utils
import http.client
import json
import platform
import socket
import ssl

SITES=('www.apple.com','apps.apple.com','www.icloud.com')


def classify(status,date,now,age=None):
    if type(status) is not int or not 100<=status<=599:
        raise ValueError('response status')
    delta=None
    # Cached storefront pages carry the origin Date plus their cache Age.
    valid_age=age is None or (isinstance(age,str) and age.isascii() and age.isdecimal() and len(age)<=10)
    if isinstance(date,str) and valid_age:
        try:
            dt=email.utils.parsedate_to_datetime(date)
            if dt.tzinfo is not None:
                delta=round((now-dt).total_seconds())-int(age or 0)
        except (ValueError,TypeError,OverflowError):
            pass
    return dict(tls_verified=True,http_status=status,public_response=200<=status<400,
                date_within_5min=None if delta is None else abs(delta)<=300)


def fetch(host):
    if host not in SITES:
        raise ValueError('unknown service')
    conn=http.client.HTTPSConnection(host,timeout=7,context=ssl.create_default_context())
    try:
        conn.request('HEAD','/',headers={'Connection':'close'})
        with conn.getresponse() as res:
            return classify(res.status,res.getheader('Date'),datetime.datetime.now(datetime.timezone.utc),res.getheader('Age'))
    except socket.gaierror:
        return dict(error='dns')
    except ssl.SSLCertVerificationError:
        return dict(error='certificate')
    except ssl.SSLError:
        return dict(error='tls')
    except TimeoutError:
        return dict(error='timeout')
    except (OSError,http.client.HTTPException):
        return dict(error='transport')
    finally:
        conn.close()


def audit():
    return dict(os=platform.system(),requests='public HEAD only',
                hosts={host:fetch(host) for host in SITES},account_tested=False,
                cloud_sync_tested=False,store_download_tested=False)


def test():
    now=datetime.datetime(2026,1,1,tzinfo=datetime.timezone.utc)
    for diff in [-301,-300,0,300,301]:
        date=email.utils.format_datetime(now+datetime.timedelta(seconds=diff))
        assert classify(200,date,now)['date_within_5min']==(abs(diff)<=300)
    for date in [None,'','not a date','Thu, 01 Jan 2026 00:00:00']:
        assert classify(200,date,now)['date_within_5min'] is None
    for status in [200,301,304,403,405,503]:
        assert classify(status,None,now)['public_response']==(status<400)
    try:
        fetch('localhost')
    except ValueError:
        pass
    else:
        raise AssertionError('unexpected destination')
    old=email.utils.format_datetime(now-datetime.timedelta(seconds=524))
    assert classify(200,old,now,"524")['date_within_5min']
    assert classify(200,old,now,"-1")['date_within_5min'] is None
    assert classify(200,old,now,"")['date_within_5min'] is None
    print('19 HTTP, clock and destination checks passed offline')


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    mode=cli.add_mutually_exclusive_group(required=True)
    mode.add_argument('--public-head',action='store_true')
    mode.add_argument('--selftest',action='store_true')
    if cli.parse_args().selftest:
        test()
    else:
        print(json.dumps(audit(),indent=2))
