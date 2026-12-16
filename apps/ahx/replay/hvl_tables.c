#include "hvl_replay.h"
#include "hvl_tables.h"

const uint16 lentab[45] = { 3, 7, 0xf, 0x1f, 0x3f, 0x7f, 3, 7, 0xf, 0x1f, 0x3f, 0x7f,
    0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,
    0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,0x7f,
    (0x280*3)-1 };

const int16 vib_tab[64] =
{
  0,24,49,74,97,120,141,161,180,197,212,224,235,244,250,253,
  255,253,250,244,235,224,212,197,180,161,141,120,97,74,49,24,
  0,-24,-49,-74,-97,-120,-141,-161,-180,-197,-212,-224,-235,-244,-250,-253,
  -255,-253,-250,-244,-235,-224,-212,-197,-180,-161,-141,-120,-97,-74,-49,-24
};

const uint16 period_tab[61] =
{
  0x0000, 0x0D60, 0x0CA0, 0x0BE8, 0x0B40, 0x0A98, 0x0A00, 0x0970,
  0x08E8, 0x0868, 0x07F0, 0x0780, 0x0714, 0x06B0, 0x0650, 0x05F4,
  0x05A0, 0x054C, 0x0500, 0x04B8, 0x0474, 0x0434, 0x03F8, 0x03C0,
  0x038A, 0x0358, 0x0328, 0x02FA, 0x02D0, 0x02A6, 0x0280, 0x025C,
  0x023A, 0x021A, 0x01FC, 0x01E0, 0x01C5, 0x01AC, 0x0194, 0x017D,
  0x0168, 0x0153, 0x0140, 0x012E, 0x011D, 0x010D, 0x00FE, 0x00F0,
  0x00E2, 0x00D6, 0x00CA, 0x00BE, 0x00B4, 0x00AA, 0x00A0, 0x0097,
  0x008F, 0x0087, 0x007F, 0x0078, 0x0071
};

const int32 stereopan_left[5]  = { 128,  96,  64,  32,   0 };
const int32 stereopan_right[5] = { 128, 160, 193, 225, 255 };

#include "hvl_filter_data.inc"

int8 waves[WAVES_SIZE];

const uint32 panning_left[256] = {
    255, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 253,
    253, 253, 253, 253, 253, 252, 252, 252, 252, 252, 251, 251, 251, 250, 250, 250,
    250, 249, 249, 249, 248, 248, 248, 247, 247, 246, 246, 246, 245, 245, 244, 244,
    244, 243, 243, 242, 242, 241, 241, 240, 240, 239, 239, 238, 237, 237, 236, 236,
    235, 234, 234, 233, 233, 232, 231, 231, 230, 229, 229, 228, 227, 227, 226, 225,
    224, 224, 223, 222, 221, 221, 220, 219, 218, 217, 217, 216, 215, 214, 213, 212,
    212, 211, 210, 209, 208, 207, 206, 205, 204, 203, 202, 201, 201, 200, 199, 198,
    197, 196, 195, 194, 193, 192, 191, 189, 188, 187, 186, 185, 184, 183, 182, 181,
    180, 179, 178, 176, 175, 174, 173, 172, 171, 170, 168, 167, 166, 165, 164, 162,
    161, 160, 159, 158, 156, 155, 154, 153, 151, 150, 149, 148, 146, 145, 144, 142,
    141, 140, 139, 137, 136, 135, 133, 132, 131, 129, 128, 127, 125, 124, 122, 121,
    120, 118, 117, 116, 114, 113, 111, 110, 109, 107, 106, 104, 103, 101, 100, 99,
    97, 96, 94, 93, 91, 90, 88, 87, 85, 84, 82, 81, 79, 78, 77, 75,
    74, 72, 71, 69, 68, 66, 64, 63, 61, 60, 58, 57, 55, 54, 52, 51,
    49, 48, 46, 45, 43, 42, 40, 38, 37, 35, 34, 32, 31, 29, 28, 26,
    24, 23, 21, 20, 18, 17, 15, 14, 12, 10, 9, 7, 6, 4, 3, 0,
};
const uint32 panning_right[256] = {
    0, 1, 3, 4, 6, 7, 9, 10, 12, 14, 15, 17, 18, 20, 21, 23,
    24, 26, 28, 29, 31, 32, 34, 35, 37, 38, 40, 42, 43, 45, 46, 48,
    49, 51, 52, 54, 55, 57, 58, 60, 61, 63, 64, 66, 68, 69, 71, 72,
    74, 75, 77, 78, 79, 81, 82, 84, 85, 87, 88, 90, 91, 93, 94, 96,
    97, 99, 100, 101, 103, 104, 106, 107, 109, 110, 111, 113, 114, 116, 117, 118,
    120, 121, 122, 124, 125, 127, 128, 129, 131, 132, 133, 135, 136, 137, 139, 140,
    141, 142, 144, 145, 146, 148, 149, 150, 151, 153, 154, 155, 156, 158, 159, 160,
    161, 162, 164, 165, 166, 167, 168, 170, 171, 172, 173, 174, 175, 176, 178, 179,
    180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 191, 192, 193, 194, 195, 196,
    197, 198, 199, 200, 201, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211,
    212, 212, 213, 214, 215, 216, 217, 217, 218, 219, 220, 221, 221, 222, 223, 224,
    224, 225, 226, 227, 227, 228, 229, 229, 230, 231, 231, 232, 233, 233, 234, 234,
    235, 236, 236, 237, 237, 238, 239, 239, 240, 240, 241, 241, 242, 242, 243, 243,
    244, 244, 244, 245, 245, 246, 246, 246, 247, 247, 248, 248, 248, 249, 249, 249,
    250, 250, 250, 250, 251, 251, 251, 252, 252, 252, 252, 252, 253, 253, 253, 253,
    253, 253, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254,
};

void hvl_GenSawtooth( int8 *buf, uint32 len )
{
    uint32 i;
    int32  val, add;

    add = 256 / (len-1);
    val = -128;

    for( i=0; i<len; i++, val += add )
        *buf++ = (int8)val;
}

void hvl_GenTriangle( int8 *buf, uint32 len )
{
    uint32 i;
    int32  d2, d5, d1, d4;
    int32  val;
    int8   *buf2;

    d2  = len;
    d5  = len >> 2;
    d1  = 128/d5;
    d4  = -(d2 >> 1);
    val = 0;

    for( i=0; i<d5; i++ )
    {
        *buf++ = val;
        val += d1;
    }
    *buf++ = 0x7f;

    if( d5 != 1 )
    {
        val = 128;
        for( i=0; i<d5-1; i++ )
        {
            val -= d1;
            *buf++ = val;
        }
    }

    buf2 = buf + d4;
    for( i=0; i<d5*2; i++ )
    {
        int8 c;

        c = *buf2++;
        if( c == 0x7f )
            c = 0x80;
        else
            c = -c;

        *buf++ = c;
    }
}

void hvl_GenSquare( int8 *buf )
{
    uint32 i, j;

    for( i=1; i<=0x20; i++ )
    {
        for( j=0; j<(0x40-i)*2; j++ )
            *buf++ = 0x80;
        for( j=0; j<i*2; j++ )
            *buf++ = 0x7f;
    }
}

static inline int32 clipshifted8(int32 in)
{
    int16 top = (int16)(in >> 16);
    if (top > 127) in = 127 << 16;
    else if (top < -128) in = -(128 << 16);
    return in;
}

void hvl_GenFilterWaves( const int8 *buf, int8 *lowbuf, int8 *highbuf )
{


    const int16 * mid_table = &filter_thing[0];
    const int16 * low_table = &filter_thing[1395];

    int32 freq;
    int32 i;

    for( i=0, freq = 25; i<31; i++, freq += 9 )
    {
        uint32 wv;
        const int8  *a0 = buf;

        for( wv=0; wv<6+6+0x20+1; wv++ )
        {
            int32 in, fre, high, mid, low;
            uint32  j;

            mid  = *mid_table++ * 256;
            low = *low_table++ * 256;

            for( j=0; j<=lentab[wv]; j++ )
            {
                in   = a0[j] * 65536;
                high = clipshifted8( in - mid - low );
                fre  = (high >> 8) * freq;
                mid  = clipshifted8(mid + fre);
                fre  = (mid  >> 8) * freq;
                low  = clipshifted8(low + fre);
                *highbuf++ = high >> 16;
                *lowbuf++  = low  >> 16;
            }
            a0 += lentab[wv]+1;
        }
    }
}

void hvl_GenWhiteNoise( int8 *buf, uint32 len )
{
    uint32 ays;

    ays = 0x41595321;

    do {
        uint16 ax, bx;
        int8 s;

        s = ays;

        if( ays & 0x100 )
        {
            s = 0x7f;

            if( ays & 0x8000 )
                s = 0x80;
        }

        *buf++ = s;
        len--;

        ays = (ays >> 5) | (ays << 27);
        ays = (ays & 0xffffff00) | ((ays & 0xff) ^ 0x9a);
        bx  = ays;
        ays = (ays << 2) | (ays >> 30);
        ax  = ays;
        bx  += ax;
        ax  ^= bx;
        ays  = (ays & 0xffff0000) | ax;
        ays  = (ays >> 3) | (ays << 29);
    } while( len );
}

void hvl_GenTables( void )
{
    hvl_GenSawtooth( &waves[WO_SAWTOOTH_04], 0x04 );
    hvl_GenSawtooth( &waves[WO_SAWTOOTH_08], 0x08 );
    hvl_GenSawtooth( &waves[WO_SAWTOOTH_10], 0x10 );
    hvl_GenSawtooth( &waves[WO_SAWTOOTH_20], 0x20 );
    hvl_GenSawtooth( &waves[WO_SAWTOOTH_40], 0x40 );
    hvl_GenSawtooth( &waves[WO_SAWTOOTH_80], 0x80 );
    hvl_GenTriangle( &waves[WO_TRIANGLE_04], 0x04 );
    hvl_GenTriangle( &waves[WO_TRIANGLE_08], 0x08 );
    hvl_GenTriangle( &waves[WO_TRIANGLE_10], 0x10 );
    hvl_GenTriangle( &waves[WO_TRIANGLE_20], 0x20 );
    hvl_GenTriangle( &waves[WO_TRIANGLE_40], 0x40 );
    hvl_GenTriangle( &waves[WO_TRIANGLE_80], 0x80 );
    hvl_GenSquare( &waves[WO_SQUARES] );
    hvl_GenWhiteNoise( &waves[WO_WHITENOISE], WHITENOISELEN );
    hvl_GenFilterWaves( &waves[WO_TRIANGLE_04], &waves[WO_LOWPASSES], &waves[WO_HIGHPASSES] );
}
