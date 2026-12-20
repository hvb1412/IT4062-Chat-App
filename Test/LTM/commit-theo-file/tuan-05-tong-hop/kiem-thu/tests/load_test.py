"""Kiểm thử tải localhost có thể chạy lại; dùng binary C thật, không giả lập server."""
import argparse
import asyncio
from datetime import datetime, timedelta, timezone
import json
import math
import os
from pathlib import Path
import platform
import socket
import subprocess
import tempfile
import time
import hashlib

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser()
parser.add_argument('--requests',type=int,default=200,help='Số yêu cầu/client hoặc tin/cặp')
parser.add_argument('--duration',type=float,default=5,help='Số giây tối thiểu cho mỗi kịch bản tải')
parser.add_argument('--levels',default='1,8,16,32,64')
parser.add_argument('--max-p95-ms',type=float,default=250)
args=parser.parse_args()
levels=[int(x) for x in args.levels.split(',')]
if args.requests<1 or args.duration<0 or not levels or any(x<1 or x>64 for x in levels):
    parser.error('requests phải dương; levels nằm trong 1..64')

def percentile(values,p):
    values=sorted(values)
    return round(values[max(0,math.ceil(len(values)*p)-1)],3) if values else None

def statistics(name,attempted,errors,latencies,seconds,**extra):
    success=len(latencies)
    return dict(name=name,attempted=attempted,success=success,errors=errors,
                error_percent=round(100*errors/attempted,4) if attempted else None,
                seconds=round(seconds,4),throughput_per_second=round(success/seconds,2),
                p50_ms=percentile(latencies,.50),p95_ms=percentile(latencies,.95),
                p99_ms=percentile(latencies,.99),**extra)

async def line(reader):
    return (await asyncio.wait_for(reader.readuntil(b'\r\n'),3)).decode().rstrip('\r\n')

async def command(peer,text):
    reader,writer=peer
    writer.write(text.encode()+b'\r\n');await writer.drain()
    while True:
        response=await line(reader)
        if response.startswith(('EVENT ','ITEM ')):continue
        return response

async def close(peer):
    peer[1].close()
    try:await peer[1].wait_closed()
    except OSError:pass

class RunningServer:
    async def start(self):
        self.temp=tempfile.TemporaryDirectory()
        with socket.socket() as s:
            s.bind(('127.0.0.1',0));self.port=s.getsockname()[1]
        env=dict(os.environ,CHAT_LOG=str(Path(self.temp.name)/'server.log'),
                 CHAT_GUEST_SECONDS='120',CHAT_IDLE_SECONDS='120',CHAT_WRITE_SECONDS='30')
        self.process=subprocess.Popen([str(root/'build/load/server'),'127.0.0.1',str(self.port)],
                                      stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,env=env)
        for _ in range(200):
            if self.process.poll() is not None:raise RuntimeError('Server thoát lúc khởi động')
            try:
                peer=await self.connect()
                assert await command(peer,'PING')=='100 PONG'
                assert await command(peer,'QUIT')=='100 BYE'
                await close(peer)
                return self
            except OSError:await asyncio.sleep(.02)
        raise RuntimeError('Server chưa sẵn sàng')
    async def connect(self):
        return await asyncio.wait_for(asyncio.open_connection('127.0.0.1',self.port),8)
    async def stop(self):
        if self.process.poll() is None:self.process.terminate()
        code=await asyncio.to_thread(self.process.wait,5)
        self.temp.cleanup()
        if code!=0:raise RuntimeError(f'Server exit code={code}')

async def ping_phase(server,count,requests):
    peers=await asyncio.gather(*(server.connect() for _ in range(count)))
    errors=0;latencies=[];attempted=0
    deadline=time.perf_counter()+args.duration
    async def worker(peer):
        nonlocal errors,attempted
        done=0
        while done<requests or time.perf_counter()<deadline:
            done+=1;attempted+=1
            start=time.perf_counter()
            try:
                response=await command(peer,'PING')
                if response!='100 PONG':raise RuntimeError(response)
                latencies.append((time.perf_counter()-start)*1000)
            except (OSError,ValueError,RuntimeError,asyncio.TimeoutError,asyncio.IncompleteReadError):errors+=1
    start=time.perf_counter()
    try:await asyncio.gather(*(worker(peer) for peer in peers))
    finally:await asyncio.gather(*(close(peer) for peer in peers))
    return statistics(f'PING/{count} clients',attempted,errors,latencies,time.perf_counter()-start,
                      concurrent_clients=count)

async def chat_phase(server,pairs,requests):
    peers=[await server.connect() for _ in range(pairs*2)]
    # Khởi tạo tài khoản ngoài cửa sổ đo thông lượng tin nhắn.
    for i,peer in enumerate(peers):
        assert (await command(peer,f'REGISTER load{i:03d} password123')).startswith('100 ')
        assert (await command(peer,f'LOGIN load{i:03d} password123')).startswith('100 ')
    for i in range(pairs):
        assert (await command(peers[2*i],f'ADD load{2*i+1:03d}')).startswith('100 ')
        assert (await command(peers[2*i+1],f'ACCEPT load{2*i:03d}')).startswith('100 ')
    errors=0;latencies=[];attempted=0
    deadline=time.perf_counter()+args.duration
    async def worker(i):
        nonlocal errors,attempted
        sender,receiver=peers[2*i:2*i+2]
        sequence=0
        while sequence<requests or time.perf_counter()<deadline:
            sequence+=1;attempted+=1
            body=f'pair-{i}-message-{sequence}'
            start=time.perf_counter()
            try:
                assert await command(sender,f'MSG load{2*i+1:03d} {body}')=='100 SENT'
                while True:
                    event=await line(receiver[0])
                    if event.startswith('EVENT DM '):break
                assert event==f'EVENT DM load{2*i:03d} {body}'
                latencies.append((time.perf_counter()-start)*1000)
            except (AssertionError,OSError,RuntimeError,asyncio.TimeoutError,asyncio.IncompleteReadError):errors+=1
    start=time.perf_counter()
    try:await asyncio.gather(*(worker(i) for i in range(pairs)))
    finally:await asyncio.gather(*(close(peer) for peer in peers))
    return statistics(f'CHAT/{pairs} pairs',attempted,errors,latencies,time.perf_counter()-start,
                      concurrent_clients=pairs*2,latency_metric='Sender request to receiver event verified')

async def capacity_phase(server):
    peers=[]
    try:
        # PING xác nhận từng kết nối thực sự được server nhận, không chỉ hoàn tất TCP handshake.
        for _ in range(64):
            peer=await server.connect();assert await command(peer,'PING')=='100 PONG';peers.append(peer)
        extra=await server.connect()
        rejected=False
        try:
            extra[1].write(b'PING\r\n');await extra[1].drain()
            rejected=await asyncio.wait_for(extra[0].read(1),3)==b''
        except (ConnectionResetError,BrokenPipeError):rejected=True
        finally:await close(extra)
        healthy=all(result=='100 PONG' for result in await asyncio.gather(*(command(p,'PING') for p in peers)))
        return {'name':'CAPACITY/64+1','held_clients':64,'extra_connection_rejected':rejected,
                'existing_clients_healthy':healthy,'passed':rejected and healthy}
    finally:await asyncio.gather(*(close(peer) for peer in peers))

async def slow_phase(server):
    peer=await server.connect()
    peer[1].write(b'PI');await peer[1].drain()
    try:
        result=await ping_phase(server,8,100)
        result['name']='SLOW/one incomplete frame + 8 active clients'
        return result
    finally:await close(peer)

def resources(pid):
    try:
        status=Path(f'/proc/{pid}/status').read_text()
        rss=int(next(x.split()[1] for x in status.splitlines() if x.startswith('VmRSS:')))
        stat=Path(f'/proc/{pid}/stat').read_text().split(') ',1)[1].split()
        cpu=(int(stat[11])+int(stat[12]))/os.sysconf('SC_CLK_TCK')
        return rss,cpu
    except (OSError,StopIteration):return 0,0

async def main():
    (root/'build/load').mkdir(parents=True,exist_ok=True);(root/'reports').mkdir(exist_ok=True)
    source=root/'server.c' if (root/'server.c').exists() else next(
        p/'commit-theo-file/tuan-05-tong-hop/nguoi-a/A05-server.c' for p in [root,*root.parents]
        if (p/'commit-theo-file/tuan-05-tong-hop/nguoi-a/A05-server.c').exists())
    subprocess.run(['gcc','-std=c11','-Wall','-Wextra','-Wpedantic','-Werror','-O2',str(source),
                    '-o',str(root/'build/load/server')],check=True)
    server=await RunningServer().start()
    initial_rss,initial_cpu=resources(server.process.pid);peak_rss=initial_rss
    stop=asyncio.Event()
    async def monitor():
        nonlocal peak_rss
        while not stop.is_set():
            peak_rss=max(peak_rss,resources(server.process.pid)[0]);await asyncio.sleep(.05)
    watcher=asyncio.create_task(monitor());results=[]
    try:
        for level in levels:
            results.append(await ping_phase(server,level,args.requests));await asyncio.sleep(.1)
        results.append(await slow_phase(server));await asyncio.sleep(.1)
        results.append(await chat_phase(server,16,args.requests));await asyncio.sleep(.1)
        results.append(await capacity_phase(server))
        final_rss,final_cpu=resources(server.process.pid)
    finally:
        stop.set();await watcher;await server.stop()
    for result in results:
        if 'errors' in result:
            result['passed']=result['errors']==0 and result['p95_ms'] is not None and result['p95_ms']<args.max_p95_ms
    report={'timestamp':datetime.now(timezone(timedelta(hours=7))).isoformat(),
            'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
            'minimum_duration_per_scenario_seconds':args.duration,
            'compiler_flags':'-std=c11 -Wall -Wextra -Wpedantic -Werror -O2',
            'environment':platform.platform(),'transport':'localhost TCP; same WSL host client/server',
            'limits':{'server_max_clients':64,'max_p95_ms':args.max_p95_ms,'max_error_percent':0},
            'resources':{'initial_rss_kib':initial_rss,'peak_rss_kib':peak_rss,'final_rss_kib':final_rss,
                         'server_cpu_seconds':round(max(0,final_cpu-initial_cpu),3)},
            'results':results,'passed':all(x['passed'] for x in results)}
    (root/'reports/load.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    rows=['# Kết quả kiểm thử tải','',f"Thời điểm: {report['timestamp']}",'',
          '| Kịch bản | Thành công | Lỗi | Thông lượng/s | p95 ms | p99 ms | Đạt |',
          '|---|---:|---:|---:|---:|---:|---|']
    for x in results:
        rows.append(f"| {x['name']} | {x.get('success','—')} | {x.get('errors','—')} | {x.get('throughput_per_second','—')} | {x.get('p95_ms','—')} | {x.get('p99_ms','—')} | {x['passed']} |")
    rows+=['',f'RSS cực đại: {peak_rss} KiB. CPU server: {report["resources"]["server_cpu_seconds"]} giây.',
           '', 'Kết quả trên localhost WSL, không suy ra năng lực production hoặc hiệu năng qua LAN/Internet.']
    (root/'reports/LOAD.md').write_text('\n'.join(rows)+'\n',encoding='utf-8')
    print(json.dumps(report,indent=2))
    if not report['passed']:raise SystemExit('Load acceptance failed; see reports/load.json')

if __name__=='__main__':asyncio.run(main())
