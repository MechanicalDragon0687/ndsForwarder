#include <3ds.h>
#include <citro2d.h>
#include <vector>
#include <string>
#include <sstream>
#include "dialog.hpp"
#include "graphics.h"
#include "settings.hpp"
#include "helpers.hpp"

void Dialog::wrapText(std::string text) {
    C2D_TextBuf buf = C2D_TextBufNew(4096);
    float maxWidth = this->width - (MENU_BORDER_HEIGHT * 2) - 20;
    float scale = getFontScale(0.67);

    std::string currentLine = "";
    std::string word = "";
    std::stringstream ss(text);

    while (ss >> word) {
        std::string testLine = currentLine + (currentLine.empty() ? "" : " ") + word;
        C2D_Text ctext;
        C2D_Font font = getFont();
        if (font) {
            C2D_TextFontParse(&ctext, font, buf, testLine.c_str());
        } else {
            C2D_TextParse(&ctext, buf, testLine.c_str());
        }
        float width = 0;
        C2D_TextGetDimensions(&ctext, scale, scale, &width, NULL);

        if (width > maxWidth && !currentLine.empty()) {
            this->message.push_back(currentLine);
            currentLine = word;
        } else {
            currentLine = testLine;
        }
    }
    if (!currentLine.empty()) {
        this->message.push_back(currentLine);
    }
    C2D_TextBufDelete(buf);
}

void Dialog::draw() {
    C2D_TextBuf buf = C2D_TextBufNew(4096);
    C2D_Text ctext;
    C2D_TextParse(&ctext,buf,"0");
    float textheight=0;
    float scale = getFontScale(0.67);
    C2D_TextGetDimensions(&ctext,scale,scale,NULL,&textheight);
    C2D_TextBufDelete(buf);

    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_SceneBegin(this->target);	
    drawPanel(this->x,this->y,0,this->width, this->height,MENU_BORDER_HEIGHT,BGColor,BORDER_COLOR);
    float drawx = this->x+MENU_BORDER_HEIGHT;
    float drawxOffset = this->options.empty() ? 0 : (this->width/this->options.size());
    float drawy = this->y+this->height-STATUS_BAR_HEIGHT-18;

    if (!this->scrollingSubtitle.empty()) {
        float contentCenter = this->x + (this->width / 2);
        float contentWidth = this->width - (MENU_BORDER_HEIGHT * 2) - 20;
        if (this->icon != nullptr) {
            const float iconX = this->x + 18;
            const float iconY = this->y + 47;
            const float iconScale = 1.75f;
            C2DExtra_DrawRectHollow(iconX-3,iconY-3,0,62,62,1,BORDER_COLOR);
            C2D_DrawImageAt(*this->icon,iconX,iconY,0,NULL,iconScale,iconScale);
            const float contentLeft = this->x + 84;
            const float contentRight = this->x + this->width - 12;
            contentCenter = (contentLeft + contentRight) / 2;
            contentWidth = contentRight - contentLeft;
        }

        if (!this->message.empty()) {
            drawText(this->x+(this->width/2),this->y+27,0,0.67,0,FOREGROUND_COLOR,this->message[0].c_str(),C2D_AlignCenter);
        }
        std::string subtitle = scrollingTextToWidth(
            this->scrollingSubtitle, contentWidth, scale, osGetTime() - this->animationStart);
        drawText(contentCenter,this->y+53,0,0.67,0,FOREGROUND_COLOR,subtitle.c_str(),C2D_AlignCenter);
        for (size_t i=1;i<this->message.size();i++) {
            drawText(contentCenter,this->y+80+((1+textheight)*(i-1)),0,0.67,0,FOREGROUND_COLOR,this->message[i].c_str(),C2D_AlignCenter);
        }
    } else {
        for (size_t i=0;i<this->message.size();i++) {
            drawText(drawx+(this->width/2),this->y+(this->height*2/12)+((1+textheight)*i),0,0.67,0,FOREGROUND_COLOR,this->message[i].c_str(),C2D_AlignCenter);
        }
    }
    for (size_t i=0;i<this->options.size();i++) {
        drawText(drawx+(drawxOffset*(i+0.5)),drawy,0,0.67,(this->selected==i)?HIGHLIGHT_BGCOLOR:BGColor,(this->selected==i)?HIGHLIGHT_FOREGROUND:FOREGROUND_COLOR, this->options[i].c_str(),C2D_AlignCenter);
    }
    if (!this->options.empty()) {
        std::string controls;
        if (this->options.size() == 1) {
            controls = "A/B/START: " + this->options[0];
        } else {
            controls = "←/→   A: " + this->options[this->selected] + "   B: " + this->options.back();
        }
        drawStatusBar(this->x,this->y+this->height-STATUS_BAR_HEIGHT,0,this->width,STATUS_BAR_HEIGHT,
            BORDER_COLOR,BGColor,BORDER_FOREGROUND,controls.c_str());
    }
    C3D_FrameEnd(0);
}
int Dialog::handle() {
    touchPosition pos;
    touchPosition oldPos;
    if (this->options.size() < 1) {
        this->draw();
        return -1;
    }
    while (aptMainLoop())
    {
        hidScanInput();
        oldPos = pos;
		u32 kDown = hidKeysDown();
        hidTouchRead(&pos);
        
        if (pos.px != oldPos.px || pos.py != oldPos.py) {
            // check tap position
        }
        
        if (kDown & KEY_LEFT) {
            if (this->selected > 0) {
                this->selected--;
            }
            else if(this->options.size() > 0) { 
                this->selected=this->options.size()-1;
            }
        }else if(kDown & KEY_RIGHT) {
            this->selected++;
            if (this->selected >= this->options.size()) this->selected=0;
        }else if(kDown & KEY_B) {
            return this->options.size()-1;
        }else if(kDown & KEY_A || kDown & KEY_START) {
            return this->selected;
        }
        this->draw();
    }
    return -1;
}
Dialog& Dialog::setIcon(const C2D_Image* image) {
    this->icon = image;
    return *this;
}

Dialog& Dialog::setScrollingSubtitle(const std::string& text) {
    this->scrollingSubtitle = text;
    this->animationStart = osGetTime();
    return *this;
}

Dialog::Dialog(C3D_RenderTarget* target, float x, float y, float width, float height, std::string message, std::initializer_list<std::string> options, int defaultChoice) {
    this->options = std::vector(options.begin(),options.end());
    this->target=target;
    this->selected=defaultChoice;
    this->x=x;
    this->y=y;
    this->width=width;
    this->height=height;
    this->wrapText(message);
}
Dialog::Dialog(C3D_RenderTarget* target, float x, float y, float width, float height, std::initializer_list<std::string> message, std::initializer_list<std::string> options, int defaultChoice) {
    this->options = std::vector(options.begin(),options.end());
    this->target=target;
    this->selected=defaultChoice;
    this->x=x;
    this->y=y;
    this->width=width;
    this->height=height;
    for (auto m : message) this->wrapText(m);
}

Dialog::Dialog(C3D_RenderTarget* target, float x, float y, float width, float height, const std::vector<std::string>& message, std::initializer_list<std::string> options, int defaultChoice) {
    this->options = std::vector(options.begin(),options.end());
    this->target=target;
    this->selected=defaultChoice;
    this->x=x;
    this->y=y;
    this->width=width;
    this->height=height;
    for (const auto& m : message) this->wrapText(m);
}
