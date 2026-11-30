from pathlib import Path
import subprocess,tempfile
r=Path(__file__).resolve().parents[1]
source=(r/'vendor/microlink/components/microlink/src/ml_coord.c').read_text()
helper=source[source.index('static void lp_trim_buffer('):source.index('/* Grow *buf to hold at least need bytes:')]
code='''#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
static int fail_realloc=0;
static void *test_realloc(void *p,size_t n){return fail_realloc?NULL:realloc(p,n);}
#define realloc test_realloc
'''+helper+'''
int main(void){
 size_t cap=65536;uint8_t *p=malloc(cap);assert(p);for(size_t i=0;i<cap;i++)p[i]=i%251;
 lp_trim_buffer(&p,&cap,24003);assert(cap==24003);for(size_t i=0;i<cap;i++)assert(p[i]==i%251);
 lp_trim_buffer(&p,&cap,24003);assert(cap==24003);
 fail_realloc=1;uint8_t *old=p;lp_trim_buffer(&p,&cap,777);assert(p==old&&cap==24003);for(size_t i=0;i<cap;i++)assert(p[i]==i%251);
 fail_realloc=0;lp_trim_buffer(&p,&cap,777);assert(cap==777);for(size_t i=0;i<cap;i++)assert(p[i]==i%251);
 lp_trim_buffer(&p,&cap,0);assert(!p&&!cap);lp_trim_buffer(&p,&cap,0);assert(!p&&!cap);
 puts("PASS: receive slack released, pending data retained, allocation failure safe, repeated cleanup safe");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'test.c').write_text(code)
 subprocess.run(['clang','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
