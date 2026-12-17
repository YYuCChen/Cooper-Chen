// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#ifndef JCW_PNG_HPP
#define JCW_PNG_HPP
#include <stdint.h>
#include <string.h>
#include <zlib.h>
namespace jcw {
// One reusable RGBA canvas plus bounded PNG destination; no per-row allocations.
// Level 1 lossless DEFLATE, filter None (flat procedural graphics + transparent runs); preserve all RGBA values.
enum { width=1280, height=480, row=width*4, rawBytes=(row+1)*height,
       maxPng=512*1024 };
inline void be32(unsigned char* p, uint32_t n) { p[0]=n>>24; p[1]=n>>16; p[2]=n>>8; p[3]=n; }
inline void chunk(unsigned char* p, const char* type, unsigned len) {
    be32(p,len); memcpy(p+4,type,4); be32(p+8+len,crc32(0,p+4,len+4));
}
// Reusable deflate stream avoids ~256 KB per-frame malloc/free heap churn inside HmiMain3D.
class Encoder {
public:
    Encoder() : ready_(false) { memset(&z_, 0, sizeof(z_)); }
    ~Encoder() { release(); }
    void release() {
        if (ready_) { deflateEnd(&z_); ready_ = false; }
    }
    unsigned encode(const unsigned char* rgba, unsigned char* dst) {
        memcpy(dst,"\211PNG\r\n\032\n",8);
        unsigned char* h=dst+16;
        be32(h,width); be32(h+4,height); h[8]=8; h[9]=6; h[10]=h[11]=h[12]=0;
        chunk(dst+8,"IHDR",13);
        if (!ready_) {
            memset(&z_,0,sizeof(z_));
            if(deflateInit2(&z_,1,Z_DEFLATED,15,8,Z_DEFAULT_STRATEGY)!=Z_OK) return 0;
            ready_ = true;
        } else if (deflateReset(&z_) != Z_OK) {
            release();
            memset(&z_,0,sizeof(z_));
            if(deflateInit2(&z_,1,Z_DEFLATED,15,8,Z_DEFAULT_STRATEGY)!=Z_OK) return 0;
            ready_ = true;
        }
        z_.next_out=dst+41; z_.avail_out=maxPng-57;
        unsigned char line[row+1]; line[0]=0;
        int rc=Z_OK;
        for(int y=0; y<height && rc==Z_OK; ++y) {
            memcpy(line+1,rgba+y*row,row); z_.next_in=line; z_.avail_in=sizeof(line);
            rc=deflate(&z_,y+1==height ? Z_FINISH : Z_NO_FLUSH);
            if(z_.avail_in) { rc=Z_BUF_ERROR; break; }
        }
        unsigned n=z_.total_out;
        if(rc!=Z_STREAM_END) { release(); return 0; }
        chunk(dst+33,"IDAT",n); chunk(dst+45+n,"IEND",0); return n+57;
    }
private:
    z_stream z_;
    bool ready_;
};
inline unsigned encode(const unsigned char* rgba, unsigned char* dst) {
    Encoder enc;
    return enc.encode(rgba, dst);
}
}
#endif
