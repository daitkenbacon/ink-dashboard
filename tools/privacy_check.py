"""Fail before publishing personal network identifiers or device artifacts.
Scans Git's staged blobs (not an unrelated working-tree copy).
"""
import ipaddress,re,subprocess,sys
names=subprocess.check_output(['git','diff','--cached','--name-only','--diff-filter=ACMR','-z']).decode().split('\0');bad=[]
for name in filter(None,names):
 raw=subprocess.check_output(['git','show',':'+name]);text=raw.decode('utf-8',errors='ignore')
 patterns=[r'\btail[a-z0-9]+\.ts\.net\b',r'\btskey-[a-zA-Z0-9_-]+',r'-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----',r'/' + r'Users/[^/\s]+',r'\b(?:nodekey|privkey|machinekey):[a-f0-9]{32,}']
 if name.endswith(('.bin','.elf','.log','.zip')) or 'backup' in name.lower():bad.append((name,'device/build artifact'))
 for pattern in patterns:
  if re.search(pattern,text,re.I):bad.append((name,'private identifier or key'))
 for value in re.findall(r'(?<![\w.])(?:\d{1,3}\.){3}\d{1,3}(?![\w.])',text):
  try:ip=ipaddress.ip_address(value)
  except ValueError:continue
  if ip in ipaddress.ip_network((1681915904,10)) or ip in ipaddress.ip_network((3232235520,16)) or ip in ipaddress.ip_network((167772160,8)) or ip in ipaddress.ip_network((2886729728,12)):bad.append((name,'private network address'))
if bad:
 for name,reason in sorted(set(bad)):print(name+': '+reason)
 sys.exit(1)
print('PASS: staged files contain no matched private network identifiers, keys, or device artifacts.')
