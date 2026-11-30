"""Loopback-only USB setup. No credential logging or config files on disk."""
import argparse,json,threading,time
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
import serial
from serial.tools import list_ports
parser=argparse.ArgumentParser();parser.add_argument('--port');parser.add_argument('--listen',type=int,default=8765);args=parser.parse_args()
ports=[p.device for p in list_ports.comports() if p.vid==0x1a86 and p.pid==0x55d3]
if not args.port and len(ports)!=1:raise SystemExit('Specify --port for your ESP32 USB serial device.')
usb=serial.Serial();usb.port=args.port or ports[0];usb.baudrate=115200;usb.timeout=.3;usb.dtr=False;usb.rts=False;usb.open()
origin=f'http://127.0.0.1:{args.listen}';state={};settings={};lock=threading.Lock();write_lock=threading.Lock()
def update_state(value):
 if 'calendars' in value:settings.clear();settings.update(value)
 elif 'vpn' in value:
  # Keep the save acknowledgement until the next save, even across status polls.
  saved=state.get('settings_saved');state.clear();state.update(value);state['received_at']=time.time()
  if isinstance(saved,bool):state['settings_saved']=saved
 else:state.update(value)
def command(o):
 with write_lock:usb.write(b'\n'+json.dumps(o,separators=(',',':')).encode()+b'\n')
def monitor():
 due=0
 while True:
  if time.monotonic()>due:command({'cmd':'status'});command({'cmd':'get_settings'});due=time.monotonic()+4
  line=usb.readline()
  if b'INK:' not in line:continue
  try:value=json.loads(line.split(b'INK:',1)[1])
  except (ValueError,UnicodeDecodeError):continue
  with lock:
   update_state(value)
class Handler(BaseHTTPRequestHandler):
 def log_message(self,*args):pass
 def allowed(self):return self.headers.get('Host')==f'127.0.0.1:{args.listen}'
 def send(self,code,data,kind='application/json'):
  raw=data.encode();self.send_response(code);self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(raw)));self.send_header('Cache-Control','no-store');self.send_header('X-Frame-Options','DENY');self.send_header('Referrer-Policy','no-referrer');self.end_headers();self.wfile.write(raw)
 def do_GET(self):
  if not self.allowed():return self.send(403,'{}')
  if self.path=='/':return self.send(200,Path(__file__).with_name('setup.html').read_text(),'text/html; charset=utf-8')
  if self.path in ('/state','/settings'):
   with lock:result=dict(state if self.path=='/state' else settings)
   return self.send(200,json.dumps(result))
  self.send(404,'{}')
 def do_POST(self):
  if not self.allowed() or self.headers.get('Origin')!=origin:return self.send(403,'{}')
  try:
   n=int(self.headers.get('Content-Length','0'))
   if not 0<n<2800:raise ValueError()
   data=json.loads(self.rfile.read(n))
   if self.path=='/wifi':
    ssid=data['ssid'];pw=data['password']
    if not isinstance(ssid,str) or not isinstance(pw,str) or not 1<=len(ssid.encode())<=31 or len(pw.encode())>63:raise ValueError()
    command({'cmd':'wifi','ssid':ssid,'password':pw})
   elif self.path=='/settings':
    if not isinstance(data,dict):raise ValueError()
    with lock:state.pop('settings_saved',None)
    command({'cmd':'settings','settings':data})
   else:return self.send(404,'{}')
   self.send(202,'{"queued":true}')
  except (ValueError,KeyError,TypeError):self.send(400,'{"error":"Invalid settings"}')
threading.Thread(target=monitor,daemon=True).start()
print(f'USB setup: {origin} (keep this running only during setup)',flush=True)
ThreadingHTTPServer(('127.0.0.1',args.listen),Handler).serve_forever()
