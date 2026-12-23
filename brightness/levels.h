#pragma once
/* AC default, DC default, then the levels confirmed on the panel. */
static int CopyLevels(unsigned long capacity, unsigned char *count, unsigned char *values)
{
    static const unsigned char levels[]={100,80,20,40,60,80,100};
    if (!count || !values || capacity<sizeof(levels)) return 0;
    for (unsigned i=0;i<sizeof(levels);i++) values[i]=levels[i];
    *count=(unsigned char)sizeof(levels);
    return 1;
}

static unsigned char Nearest(unsigned char input)
{
    if (input<=20) return 20;
    return (unsigned char)(((input+10)/20)*20);
}
