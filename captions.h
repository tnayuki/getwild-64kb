#pragma once
// Include after figure.h. The packed and standalone byte streams are identical.

static int captionWord(const unsigned char *p) {
    return p[0]+256*p[1];
}

// Wine can substitute a Latin-only face even if CreateFontA succeeds. Test the
// actual UTF-16 line and try other installed faces before the system fallback.
static HFONT captionFont(int en,const WCHAR *text,int n) {
    static const char *const faces[]={
        "Yu Gothic","Meiryo","MS Gothic",NULL
    };
    HFONT font=NULL;
    for (int i=0;i<(int)(sizeof faces/sizeof faces[0]);i++) {
        HFONT next=CreateFontA(en?-76:-72,0,0,0,en?700:600,0,0,0,
            en?ANSI_CHARSET:SHIFTJIS_CHARSET,OUT_TT_PRECIS,CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY,VARIABLE_PITCH|FF_SWISS,en?"Arial":faces[i]);
        if (!next) continue;
        if (!SelectObject(canvas,next)) { DeleteObject(next); continue; }
        if (font) DeleteObject(font);
        font=next;
        if (en || !faces[i]) break;
        // Do not accept an arbitrary Wine fallback when one of the
        // following Windows faces is installed under its own family name.
        char actual[64];
        if (GetTextFaceA(canvas,sizeof actual,actual) && (unsigned char)actual[0]<128 && lstrcmpiA(actual,faces[i])) continue;
        WORD glyphs[64];
        if (GetGlyphIndicesW(canvas,text,n,glyphs,GGI_MARK_NONEXISTING_GLYPHS)!=(DWORD)n) break;
        int j=0;
        while (j<n && glyphs[j] && glyphs[j]!=0xffff) ++j;
        if (j==n) break;
    }
    return font;
}

static void subtitles(double beat) {
    // Absolute song time in hundredths of a beat. At shared boundaries the
    // next card replaces the old one, with no overlap or extra blank frame.
    int now=(int)(beat*100+.0000001);
    const unsigned char *p=captionData;
    while (p<captionData+sizeof captionData) {
        if (now<captionWord(p)) return;
        if (now<captionWord(p+2)) {
            const unsigned char *s=p+6;
            for (int line=0;line<2;line++) {
                int en=p[4+line]>>7, n=p[4+line]&63;
                if (!n) break;
                WCHAR text[64];
                for (int j=0;j<n;j++,s+=2) text[j]=(WCHAR)captionWord(s);
                // The 960 x 146 caption layer is doubled onto the upper-left
                // 1920 x 1080 part of the larger shared DIB.
                int state=SaveDC(canvas);
                if (!state) continue;
                HFONT font=captionFont(en,text,n);
                if (font) {
                    SetBkMode(canvas,TRANSPARENT);
                    SetTextAlign(canvas,TA_CENTER|TA_BASELINE);
                    int gap=en?2:5;
                    SetTextCharacterExtra(canvas,gap);
                    SIZE size;
                    if (GetTextExtentPoint32W(canvas,text,n,&size)) {
                        int w=size.cx-gap;
                        if (w>1576) {
                            // Keep the glyph height while fitting long lines.
                            float sx=1576.f/w;
                            XFORM xf={sx,0,0,1,960*(1-sx),0};
                            SetGraphicsMode(canvas,GM_ADVANCED);
                            SetWorldTransform(canvas,&xf);
                        }
                        int y=832+104*line;
                        // One unoutlined pass. The shared tape pass softens
                        // the lettering along with the rest of the frame.
                        SetTextColor(canvas,RGB(237,246,255));
                        TextOutW(canvas,960,y,text,n);
                    }
                }
                RestoreDC(canvas,state);
                if (font) DeleteObject(font);
            }
            return;
        }
        p+=6+2*((p[4]&63)+(p[5]&63));
    }
}
