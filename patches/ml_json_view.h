/* Allocation-free JSON validation and object views for low-memory netmap reads. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdint.h>
typedef struct {const char *p;size_t n;} jv_span;
typedef struct {const char *p,*end;} jv_iter;
static const char *jv_ws(const char *p,const char *end){while(p<end&&(*p==' '||*p=='\n'||*p=='\r'||*p=='\t'))p++;return p;}
static int jv_hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
static bool jv_string(const char **at,const char *end){
 const char *p=*at;if(p>=end||*p++!='"')return false;
 while(p<end){unsigned char ch=*p++;if(ch=='"'){*at=p;return true;}if(ch<32)return false;if(ch=='\\'){
  if(p>=end){return false;}
  ch=*p++;if(ch=='u'){for(int i=0;i<4;i++)if(p>=end||jv_hex(*p++)<0)return false;}
  else if(!ch||!strchr("\"\\/bfnrt",ch))return false;
 }}return false;
}
static bool jv_value(const char **at,const char *end,unsigned depth){
 if(depth>32){return false;}
 const char *p=jv_ws(*at,end);if(p==end)return false;
 if(*p=='"'){if(!jv_string(&p,end))return false;}
 else if(*p=='{'||*p=='['){char open=*p++,close=open=='{'?'}':']';p=jv_ws(p,end);
  if(p<end&&*p==close)p++;
  else for(;;){if(open=='{'){if(!jv_string(&p,end))return false;p=jv_ws(p,end);if(p==end||*p++!=':')return false;}
   if(!jv_value(&p,end,depth+1)){return false;}
   p=jv_ws(p,end);if(p==end)return false;if(*p==close){p++;break;}if(*p++!=',')return false;p=jv_ws(p,end);
  }
 }else if(*p=='t'||*p=='f'||*p=='n'){const char *word=*p=='t'?"true":*p=='f'?"false":"null";size_t n=strlen(word);if((size_t)(end-p)<n||memcmp(p,word,n))return false;p+=n;}
 else {if(*p=='-')p++;if(p==end)return false;if(*p=='0')p++;else{if(*p<'1'||*p>'9')return false;do{p++;}while(p<end&&*p>='0'&&*p<='9');}
  if(p<end&&*p=='.'){p++;if(p==end||*p<'0'||*p>'9')return false;do{p++;}while(p<end&&*p>='0'&&*p<='9');}
  if(p<end&&(*p=='e'||*p=='E')){p++;if(p<end&&(*p=='+'||*p=='-'))p++;if(p==end||*p<'0'||*p>'9')return false;do{p++;}while(p<end&&*p>='0'&&*p<='9');}
 }
 *at=p;return true;
}
static bool jv_validate(jv_span s){const char *p=s.p;return s.p&&jv_value(&p,s.p+s.n,0)&&jv_ws(p,s.p+s.n)==s.p+s.n;}
static bool jv_open(jv_span object,jv_iter *it){const char *p=jv_ws(object.p,object.p+object.n);if(p==object.p+object.n||*p!='{')return false;it->p=p+1;it->end=object.p+object.n;return true;}
/* Call only on an object inside a validated document. */
static bool jv_next(jv_iter *it,jv_span *key,jv_span *value){
 const char *p=jv_ws(it->p,it->end);if(p<it->end&&*p==',')p=jv_ws(p+1,it->end);if(p==it->end||*p=='}')return false;
 key->p=p;if(!jv_string(&p,it->end))return false;key->n=p-key->p;p=jv_ws(p,it->end);if(p==it->end||*p++!=':')return false;
 p=jv_ws(p,it->end);value->p=p;if(!jv_value(&p,it->end,0))return false;value->n=p-value->p;it->p=p;return true;
}
static bool jv_key_is(jv_span key,const char *name){
 const char *p=key.p+1,*end=key.p+key.n-1;
 while(p<end){unsigned ch=(unsigned char)*p++;if(ch=='\\'){
  ch=(unsigned char)*p++;if(ch=='u'){ch=0;for(int i=0;i<4;i++)ch=ch*16+(unsigned)jv_hex(*p++);}
  else {const char *codes="bfnrt",*v=strchr(codes,ch);if(v)ch=(unsigned char)"\b\f\n\r\t"[v-codes];}
 }if(!*name||ch!=(unsigned char)*name++)return false;}return !*name;
}
static bool jv_find(jv_span object,const char *name,jv_span *value){jv_iter it;jv_span key;if(!jv_open(object,&it))return false;while(jv_next(&it,&key,value))if(jv_key_is(key,name))return true;return false;}
