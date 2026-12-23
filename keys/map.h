#pragma once

/* Report 2 carries exactly one little-endian Consumer Page usage.
 * The physical F5/F6 positions on this Sarien emit Brightness Up and
 * AC Full Screen View. Preserve key releases and every other usage. */
static void Remap(unsigned char *report, size_t length)
{
    if (!report || length!=3 || report[0]!=2) return;
    unsigned usage=report[1] | ((unsigned)report[2]<<8);
    switch (usage) {
        case 0x006f: report[1]=0x70; break;
        case 0x0230: report[1]=0x6f; report[2]=0; break;
        default: break;
    }
}
