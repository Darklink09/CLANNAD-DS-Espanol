#!/bin/sh
# Compila medios.wasm (FFmpeg + LAME + medios.c) y, si se le da la pagina, lo pone en ella.
# Necesita Python 3, make, tar y Zig 0.17.1:  pip install ziglang==0.17.1
# Uso:  sh construir.sh [index.html]
set -e
A=$(cd "$(dirname "$0")" && pwd); O="$A/obj"; mkdir -p "$O"; cd "$O"
Z="python3 -m ziglang"; BL="-target wasm32-wasi -mcpu=generic+simd128+bulk_memory+nontrapping_fptoint+sign_ext -fno-sanitize=all"
for x in "cc:cc $BL" "ar:ar" "ranlib:ranlib"; do printf '#!/bin/sh\nexec %s %s "$@"\n' "$Z" "${x#*:}" > "w${x%%:*}"; chmod +x "w${x%%:*}"; done
[ -d ffmpeg ] || { mkdir ffmpeg; tar xf "$A"/ffmpeg-6.1.1.tar.xz -C ffmpeg --strip-components=1; }
[ -d lame ] || { mkdir lame; tar xf "$A"/lame-3.100.tar.gz -C lame --strip-components=1; }
# FFmpeg: solo H.264, ATRAC3+ y MPEG-1. WebAssembly no tiene mmap ni archivos temporales
if [ ! -f ff/listo ]; then mkdir -p ff; cd ff
../ffmpeg/configure --cc="$O/wcc" --ld="$O/wcc" --ar="$O/war" --ranlib="$O/wranlib" --nm=nm --enable-cross-compile --target-os=none --arch=wasm32 --extra-cflags=-O3 \
 --disable-asm --disable-inline-asm --disable-x86asm --disable-everything --disable-programs --disable-doc --disable-network --disable-pthreads --disable-avdevice --disable-avformat \
 --disable-swresample --disable-swscale --disable-avfilter --disable-iconv --disable-zlib --disable-bzlib --disable-lzma --disable-debug --disable-stripping \
 --enable-decoder=h264,atrac3p --enable-encoder=mpeg1video --enable-parser=h264
sed 's/#define HAVE_MMAP 1/#define HAVE_MMAP 0/' config.h > c.h; echo '#define tempnam(a,b) ((char*)0)' >> c.h; mv c.h config.h
make -j4 libavcodec/libavcodec.a libavutil/libavutil.a libavcodec/sinewin.o; ../war r libavcodec/libavcodec.a libavcodec/sinewin.o; touch listo; cd ..; fi
# LAME
mkdir -p la; for s in VbrTag bitstream encoder fft gain_analysis id3tag lame newmdct presets psymodel quantize quantize_pvt reservoir set_get tables takehiro util vbrquantize version mpglib_interface; do
./wcc -O3 -w -DHAVE_CONFIG_H -I"$A" -Ilame/include -Ilame/libmp3lame -Ilame/mpglib -c lame/libmp3lame/$s.c -o la/$s.o; done
# union
./wcc -O3 -Wno-pointer-to-int-cast -Ilame/include -Iff -Iffmpeg -c "$A/medios.c" -o medios.o
./wcc -mexec-model=reactor -O3 -s -Wl,--gc-sections -Wl,-z,stack-size=1048576 -o ../medios.wasm medios.o la/*.o ff/libavcodec/libavcodec.a ff/libavutil/libavutil.a
ls -l ../medios.wasm; [ -z "$1" ] || { cd "$A"; python3 reemplazar.py "$1" medios.wasm; }
