/* medios.c - union pequena entre una pagina web y las bibliotecas FFmpeg y LAME, para WebAssembly.
 *
 * Decodifica H.264 y ATRAC3+ y codifica MPEG-1 y MP3. Es un modulo aparte: se puede volver a compilar con otra
 * version de cualquiera de las dos bibliotecas (ver construir.sh) y reemplazar el que trae la pagina.
 *
 * Copyright 2026 Darklink09. Licencia: LGPL 2.1 o posterior, igual que FFmpeg.
 */
#include <stdlib.h>
#include <string.h>
#include "lame.h"
#include "libavcodec/avcodec.h"
#include "libavutil/channel_layout.h"
#define SALE(n) __attribute__((export_name(n)))
SALE("pide") void*pide(unsigned n){return malloc(n);}
SALE("suelta") void suelta(void*p){free(p);}
/* salida que crece */
static unsigned char*sal;static unsigned nsal,cabe;
static int pon(const void*d,unsigned n){
    if(nsal+n>cabe){unsigned c=cabe?cabe:1<<20;while(c<nsal+n)c*=2;unsigned char*p=realloc(sal,c);if(!p)return -1;sal=p;cabe=c;}
    memcpy(sal+nsal,d,n);nsal+=n;return 0;
}
static void limpia(void){free(sal);sal=0;nsal=cabe=0;}
SALE("salida") void*salida(void){return sal;}
/* ---- MP3 estereo: mp3_abre, mp3_pon con pedazos (punto flotante en escala de 16 bits) y mp3_fin, que devuelve los bytes de salida() */
static lame_t mg;static unsigned char mb[16384];
SALE("mp3_abre") int mp3_abre(int hz,int kbps){
    limpia();mg=lame_init();if(!mg)return -1;
    lame_set_num_channels(mg,2);lame_set_in_samplerate(mg,hz);lame_set_out_samplerate(mg,hz);lame_set_mode(mg,JOINT_STEREO);lame_set_quality(mg,0);lame_set_brate(mg,kbps);
    lame_set_disable_reservoir(mg,1);lame_set_bWriteVbrTag(mg,0);lame_set_write_id3tag_automatic(mg,0);return lame_init_params(mg)<0?-1:0;
}
SALE("mp3_pon") int mp3_pon(const float*izq,const float*der,int n){
    for(int i=0;i<n;i+=1152){int r=lame_encode_buffer_float(mg,izq+i,der+i,n-i<1152?n-i:1152,mb,sizeof mb);if(r<0||(r&&pon(mb,r)))return -1;}
    return 0;
}
SALE("mp3_fin") int mp3_fin(void){int r=lame_encode_flush(mg,mb,sizeof mb);if(r>0&&pon(mb,r))r=-1;lame_close(mg);mg=0;return r<0?-1:(int)nsal;}
/* ---- ATRAC3+: cuadros seguidos de "tam" bytes, estereo. Deja en salida() las muestras (float) de un canal */
SALE("atrac3p") int atrac3p(unsigned char*d,int n,int tam,int hz,int canal){   /* d con 64 bytes de sobra al final */
    limpia();AVCodecContext*c=avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_ATRAC3P));AVPacket*p=av_packet_alloc();AVFrame*f=av_frame_alloc();int r=0;
    c->sample_rate=hz;c->block_align=tam;av_channel_layout_default(&c->ch_layout,2);if(avcodec_open2(c,c->codec,0)<0)r=-1;
    for(int i=0;!r&&i+tam<=n;i+=tam){p->data=d+i;p->size=tam;avcodec_send_packet(c,p);while(!r&&!avcodec_receive_frame(c,f)){r=pon(f->extended_data[canal],f->nb_samples*4);av_frame_unref(f);}}
    av_frame_free(&f);av_packet_free(&p);avcodec_free_context(&c);return r?-1:(int)(nsal/4);
}
/* ---- H.264 (flujo "annex B"): h264_abre, y luego h264_cuadro hasta que devuelva 0 */
static AVCodecContext*dc;static AVCodecParserContext*ps;static AVPacket*dp;static AVFrame*df;static unsigned char*dd;static int dn,fase;static int forma[2];static unsigned char*pl;
SALE("h264_abre") int h264_abre(unsigned char*d,int n){   /* d con 64 bytes de sobra al final */
    dc=avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_H264));ps=av_parser_init(AV_CODEC_ID_H264);dp=av_packet_alloc();df=av_frame_alloc();dd=d;dn=n;fase=0;return avcodec_open2(dc,dc->codec,0)<0?-1:0;
}
SALE("h264_cierra") void h264_cierra(void){av_parser_close(ps);av_frame_free(&df);av_packet_free(&dp);avcodec_free_context(&dc);free(pl);pl=0;}
SALE("h264_ancho") int h264_ancho(void){return forma[0];}
SALE("h264_alto") int h264_alto(void){return forma[1];}
SALE("h264_planos") unsigned char*h264_planos(void){   /* Y, U y V seguidos, sin huecos */
    int w=forma[0],h=forma[1];unsigned char*p=realloc(pl,w*h*3/2);if(!p)return 0;pl=p;
    for(int k=0;k<3;k++){int a=k?w/2:w,b=k?h/2:h;for(int y=0;y<b;y++,p+=a)memcpy(p,df->data[k]+y*df->linesize[k],a);}
    return pl;
}
SALE("h264_cuadro") int h264_cuadro(void){   /* 1 = hay cuadro, 0 = se acabo, -1 = otro formato */
    for(;;){
        av_frame_unref(df);
        if(!avcodec_receive_frame(dc,df)){if(df->format!=AV_PIX_FMT_YUV420P)return -1;forma[0]=df->width;forma[1]=df->height;return 1;}
        if(fase==2)return 0;
        unsigned char*x=0;int k=0;
        while(!k&&fase==0){int l=av_parser_parse2(ps,dc,&x,&k,dn?dd:0,dn,AV_NOPTS_VALUE,AV_NOPTS_VALUE,0);if(!dn){fase=1;break;}dd+=l;dn-=l;}
        if(k){dp->data=x;dp->size=k;avcodec_send_packet(dc,dp);}else{fase=2;avcodec_send_packet(dc,0);}
    }
}
/* ---- MPEG-1 sin cuadros B: mpeg1_abre, mpeg1_cuadro con Y, U y V seguidos, y mpeg1_fin devuelve los bytes de salida() */
static AVCodecContext*ec;static AVPacket*ep;static AVFrame*ef;static int ecu;
static int recoge(void){while(!avcodec_receive_packet(ec,ep)){int r=pon(ep->data,ep->size);av_packet_unref(ep);if(r)return -1;}return 0;}
SALE("mpeg1_abre") int mpeg1_abre(int w,int h,int num,int den,int q){
    limpia();ec=avcodec_alloc_context3(avcodec_find_encoder(AV_CODEC_ID_MPEG1VIDEO));ep=av_packet_alloc();ef=av_frame_alloc();ecu=0;
    ec->width=w;ec->height=h;ec->pix_fmt=AV_PIX_FMT_YUV420P;ec->time_base=(AVRational){den,num};ec->framerate=(AVRational){num,den};ec->flags|=AV_CODEC_FLAG_QSCALE;ec->global_quality=FF_QP2LAMBDA*q;
    ec->max_b_frames=0;ec->gop_size=600;ec->trellis=2;ec->mb_decision=FF_MB_DECISION_RD;ec->me_cmp=ec->me_sub_cmp=FF_CMP_SATD;ec->slices=3;
    if(avcodec_open2(ec,ec->codec,0)<0)return -1;ef->width=w;ef->height=h;ef->format=AV_PIX_FMT_YUV420P;return av_frame_get_buffer(ef,0)<0?-1:0;
}
SALE("mpeg1_cuadro") int mpeg1_cuadro(const unsigned char*d){
    if(av_frame_make_writable(ef)<0)return -1;
    for(int k=0;k<3;k++){int w=k?ec->width/2:ec->width,h=k?ec->height/2:ec->height;for(int y=0;y<h;y++,d+=w)memcpy(ef->data[k]+y*ef->linesize[k],d,w);}
    ef->pts=ecu++;ef->quality=ec->global_quality;ef->pict_type=AV_PICTURE_TYPE_NONE;return avcodec_send_frame(ec,ef)<0?-1:recoge();
}
SALE("mpeg1_fin") int mpeg1_fin(void){avcodec_send_frame(ec,0);int r=recoge();av_frame_free(&ef);av_packet_free(&ep);avcodec_free_context(&ec);return r?-1:(int)nsal;}
