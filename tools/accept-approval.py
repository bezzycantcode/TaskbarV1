#!/usr/bin/env python3
"""accept-approval.py VERSION SIGNATURE : checks an approval against the public key in src/signing.h and the installer in versions/, then saves it as versions/VERSION/signature.txt."""
import base64,hashlib,os,re,subprocess,sys,tempfile
root=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); ver,sig=sys.argv[1:3]
if not re.fullmatch(r'\d+\.\d+\.\d+',ver): sys.exit('That is not a version')
key=os.environ.get('BARSMITH_KEY') or re.search(r'#define UPDATE_KEY "([^"]*)"',open(root+'/src/signing.h').read()).group(1)
k=base64.b64decode(key,validate=True); g=base64.b64decode(sig,validate=True)
if len(k)!=64 or len(g)!=64: sys.exit('The key or the approval has the wrong length')
sha=hashlib.sha256(open(f'{root}/versions/{ver}/Barsmith-Setup.exe','rb').read()).hexdigest()
def num(b): b=b.lstrip(b'\0') or b'\0'; b=(b'\0' if b[0]>127 else b'')+b; return b'\x02'+bytes([len(b)])+b
body=num(g[:32])+num(g[32:]); der=b'\x30'+bytes([len(body)])+body
pub=bytes.fromhex('3059301306072a8648ce3d020106082a8648ce3d03010703420004')+k
with tempfile.TemporaryDirectory() as t:
    for n,d in (('k',pub),('s',der),('m',f'Barsmith update\n{ver}\n{sha}\n'.encode())): open(f'{t}/{n}','wb').write(d)
    if subprocess.run(['openssl','dgst','-sha256','-verify',t+'/k','-keyform','DER','-signature',t+'/s',t+'/m'],capture_output=True).returncode: sys.exit('NOT valid: do not publish it')
open(f'{root}/versions/{ver}/signature.txt','w').write(sig+'\n'); print('Valid. Saved for version',ver,'code',' '.join(sha[i:i+4].upper() for i in range(0,20,4)))
