/* Bounded grayscale PNG adapter. Input is copied from the synchronous registry.
 * Output uses stored DEFLATE blocks so native PNG dispatch needs no new codec. */
typedef struct { const uint8_t *p,*end; uint32_t bits; unsigned n; int bad; } bitstream;
static unsigned bits(bitstream *s,unsigned n) {
 while(s->n<n) {if(s->p==s->end){s->bad=1;return 0;}s->bits|=(uint32_t)*s->p++<<s->n;s->n+=8;}
 unsigned v=s->bits&((1u<<n)-1);s->bits>>=n;s->n-=n;return v;
}
typedef struct {unsigned count[16],symbol[288];} huffman;
static int tree(huffman *h,const uint8_t *lens,unsigned n) {
 unsigned offsets[16]={0};memset(h,0,sizeof(*h));
 for(unsigned i=0;i<n;i++){if(lens[i]>15)return 0;h->count[lens[i]]++;}
 int left=1;for(unsigned i=1;i<16;i++){left=left*2-(int)h->count[i];if(left<0)return 0;}
 for(unsigned i=1;i<15;i++)offsets[i+1]=offsets[i]+h->count[i];
 for(unsigned i=0;i<n;i++)if(lens[i])h->symbol[offsets[lens[i]]++]=i;
 return 1;
}
static unsigned symbol(bitstream *s,const huffman *h) {
 unsigned code=0,first=0,index=0;
 for(unsigned len=1;len<=15;len++) {code|=bits(s,1);unsigned count=h->count[len];
  if(code>=first && code-first<count)return h->symbol[index+code-first];
  index+=count;first=(first+count)<<1;code<<=1;}
 s->bad=1;return 0;
}
static int inflate(const uint8_t *in,unsigned size,uint8_t *out,unsigned cap) {
 if(size<6)return 0;
 bitstream s={.p=in+2,.end=in+size-4};unsigned pos=0,final;
 static const uint16_t lb[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
 static const uint8_t le[]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
 static const uint16_t db[]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
 static const uint8_t de[]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
 do {
  final=bits(&s,1);unsigned type=bits(&s,2);huffman lit,dist;
  uint8_t lens[320]={0};
  if(type==0){s.n=0;s.bits=0;unsigned n=bits(&s,16),inv=bits(&s,16);if((n^inv)!=65535 || n>cap-pos)return 0;while(n--)out[pos++]=bits(&s,8);continue;}
  if(type==1){for(unsigned i=0;i<288;i++)lens[i]=i<144?8:i<256?9:i<280?7:8;tree(&lit,lens,288);memset(lens,5,32);tree(&dist,lens,32);}
  else if(type==2){unsigned nl=bits(&s,5)+257,nd=bits(&s,5)+1,nc=bits(&s,4)+4;
   /* RFC 1951 code-length permutation. */
   static const uint8_t perm[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
   uint8_t cl[19]={0};huffman ch;
   for(unsigned i=0;i<nc;i++)cl[perm[i]]=bits(&s,3);
   if(!tree(&ch,cl,19))return 0;
   for(unsigned i=0;i<nl+nd;){unsigned c=symbol(&s,&ch),n=1,v=c;
    if(c==16){if(!i)return 0;n=bits(&s,2)+3;v=lens[i-1];}
    else if(c==17){n=bits(&s,3)+3;v=0;}else if(c==18){n=bits(&s,7)+11;v=0;}
    if(s.bad || n>nl+nd-i)return 0;while(n--)lens[i++]=v;
   }
   if(!tree(&lit,lens,nl)||!tree(&dist,lens+nl,nd))return 0;
  }else return 0;
  for(;;){unsigned c=symbol(&s,&lit);if(s.bad)return 0;if(c==256)break;
   if(c<256){if(pos==cap)return 0;out[pos++]=c;continue;}
   if(c>285)return 0;c-=257;unsigned n=lb[c]+bits(&s,le[c]);unsigned d=symbol(&s,&dist);
   if(d>=30)return 0;d=db[d]+bits(&s,de[d]);if(s.bad||d>pos||n>cap-pos)return 0;
   while(n--){out[pos]=out[pos-d];pos++;}
  }
 }while(!final && !s.bad);
 return !s.bad && pos==cap;
}
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void put32(uint8_t *p,uint32_t v){p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;}
static uint32_t png_crc(const uint8_t *p,unsigned n){uint32_t c=~0u;while(n--){c^=*p++;for(unsigned j=0;j<8;j++)c=(c>>1)^((0u-(c&1))&0xedb88320);}return ~c;}
static unsigned png_chunk(uint8_t *p,const char *tag,const uint8_t *data,unsigned n){put32(p,n);memcpy(p+4,tag,4);memcpy(p+8,data,n);put32(p+8+n,png_crc(p+4,n+4));return n+12;}
static unsigned encode_png(uint8_t *out,const uint8_t *pixels,unsigned w,unsigned h) {
 uint8_t ih[13]={0};uint8_t *raw=(void *)0xa165a8000ULL,*z=(void *)0xa165a9000ULL;unsigned n=(w+1)*h;
 put32(ih,w);put32(ih+4,h);ih[8]=8;
 for(unsigned y=0;y<h;y++){raw[y*(w+1)]=0;memcpy(raw+y*(w+1)+1,pixels+y*w,w);}
 z[0]=0x78;z[1]=1;z[2]=1;z[3]=n;z[4]=n>>8;z[5]=~n;z[6]=(~n)>>8;memcpy(z+7,raw,n);
 uint32_t a=1,b=0;for(unsigned i=0;i<n;i++){a=(a+raw[i])%65521;b=(b+a)%65521;}put32(z+7+n,b<<16|a);
 memcpy(out,"\211PNG\r\n\032\n",8);unsigned pos=8;pos+=png_chunk(out+pos,"IHDR",ih,13);pos+=png_chunk(out+pos,"IDAT",z,n+11);pos+=png_chunk(out+pos,"IEND",z,0);return pos;
}
static int adapt_icon(const z63_ui_icon_t *icon,video_icon_resource_t *small,video_icon_resource_t *outline,uint8_t *memory) {
 uint8_t *packed=(void *)0xa165a0000ULL,*raw=(void *)0xa165a2000ULL,*pixels=(void *)0xa165a4500ULL,*tile=(void *)0xa165a6900ULL,*mask=(void *)0xa165a7100ULL;unsigned packed_n=0;
 const uint8_t *p=icon->png;unsigned n=icon->png_size;
 if(n<33||memcmp(p,"\211PNG\r\n\032\n",8))return 0;
 unsigned w=be32(p+16),h=be32(p+20);if(!w||!h||w>96||h>96||p[24]!=8||p[25]!=0||p[28])return 0;
 for(unsigned pos=8;pos+12<=n;){unsigned len=be32(p+pos);if(len>n-pos-12)return 0;
  if(!memcmp(p+pos+4,"IDAT",4)){if(len>8192-packed_n)return 0;memcpy(packed+packed_n,p+pos+8,len);packed_n+=len;}pos+=len+12;}
 if(!inflate(packed,packed_n,raw,(w+1)*h))return 0;
 for(unsigned y=0;y<h;y++){unsigned filter=raw[y*(w+1)];if(filter>4)return 0;
  for(unsigned x=0;x<w;x++){int a=x?pixels[y*w+x-1]:0,b=y?pixels[(y-1)*w+x]:0,c=x&&y?pixels[(y-1)*w+x-1]:0,v=raw[y*(w+1)+1+x];
   if(filter==1)v+=a;if(filter==2)v+=b;if(filter==3)v+=(a+b)/2;
   if(filter==4){int q=a+b-c,pa=q-a,pb=q-b,pc=q-c;if(pa<0)pa=-pa;if(pb<0)pb=-pb;if(pc<0)pc=-pc;v+=pa<=pb&&pa<=pc?a:pb<=pc?b:c;}
   pixels[y*w+x]=v;
  }
 }
 for(unsigned y=0;y<32;y++)for(unsigned x=0;x<64;x++){
  unsigned fx=x*(w-1)*256/63,fy=y*(h-1)*256/31,ix=fx>>8,iy=fy>>8,dx=fx&255,dy=fy&255;
  unsigned nx=ix+1<w?ix+1:ix,ny=iy+1<h?iy+1:iy;
  unsigned v=(pixels[iy*w+ix]*(256-dx)*(256-dy)+pixels[iy*w+nx]*dx*(256-dy)+pixels[ny*w+ix]*(256-dx)*dy+pixels[ny*w+nx]*dx*dy+32768)>>16;
  tile[y*64+x]=((v+8)/17)*17;
 }
 for(int y=0;y<36;y++)for(int x=0;x<68;x++){unsigned v=0;
  for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++){int xx=x+i-2,yy=y+j-2;if(xx>=0&&xx<64&&yy>=0&&yy<32&&tile[yy*64+xx]>v)v=tile[yy*64+xx];}mask[y*68+x]=v;}
 small->png=memory;small->size=encode_png(memory,tile,64,32);
 outline->png=memory+2304;outline->size=encode_png(memory+2304,mask,68,36);return 1;
}
