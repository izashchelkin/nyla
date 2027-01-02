#define UI_HEX(h) UiColor(((h) >> 16) & 255, ((h) >> 8) & 255, (h) & 255, 255)

struct ui_style
{
    uint32_t Text;
    uint32_t TextDisabled;
    uint32_t TextHint;
    uint32_t LineNumber;
    uint32_t Panel;
    uint32_t PanelBorder;
    uint32_t Border;
    uint32_t Button;
    uint32_t ButtonHot;
    uint32_t ButtonActive;
    uint32_t Frame;
    uint32_t FrameHot;
    uint32_t FrameActive;
    uint32_t Selection;
    uint32_t Highlight;
    uint32_t HighlightText;
    uint32_t Slider;
    uint32_t SliderGrab;
    uint32_t CheckMark;
    uint32_t Scrollbar;
    uint32_t ScrollbarGrab;
    uint32_t ScrollbarGrabHot;
    uint32_t ScrollbarGrabActive;
    uint32_t Tooltip;
    uint32_t TooltipBorder;
    uint32_t Popup;
    uint32_t PopupBorder;
    uint32_t ModalDim;
    uint32_t TitleBar;
    uint32_t TitleBarActive;
    uint32_t TitleText;
    uint32_t Header;
    uint32_t HeaderHot;
    uint32_t HeaderActive;
    uint32_t Separator;
    uint32_t Progress;
    uint32_t ProgressBackground;
    uint32_t Tab;
    uint32_t TabHot;
    uint32_t TabActive;
    uint32_t NavHighlight;

    float WindowRounding;
    float ChildRounding;
    float FrameRounding;
    float PopupRounding;
    float ScrollbarRounding;
    float GrabRounding;
    float TabRounding;
    float Gloss;
    float WindowBorderSize;
    float ChildBorderSize;
    float PopupBorderSize;
    float FrameBorderSize;
    float TooltipBorderSize;

    float PanelPadding;
    float ItemSpacing;
    float FramePaddingX;
    float FramePaddingY;
    float FrameHeight;
    float Indent;
    float ScrollbarWidth;
    float GrabMinSize;
    float WindowPadding;
    float WindowTitleHeight;
    float TooltipDelay;
};

static uint32_t
UiColor(uint32_t R, uint32_t G, uint32_t B, uint32_t A)
{
    return (R & 0xFF) | ((G & 0xFF) << 8) | ((B & 0xFF) << 16) | ((A & 0xFF) << 24);
}

static void
UiStyleDefault(ui_style* Style)
{
    memset(Style, 0, sizeof(*Style));

    Style->Text                  = UI_HEX(0x000000);
    Style->TextDisabled          = UI_HEX(0x8D8D8D);
    Style->TextHint              = UI_HEX(0x8D8D8D);
    Style->LineNumber            = UI_HEX(0x808080);
    Style->Panel                 = UI_HEX(0xF2F2F2);
    Style->PanelBorder           = UI_HEX(0x5A6F8C);
    Style->Border                = UI_HEX(0x7A8799);
    Style->Button                = UI_HEX(0xE6E6E6);
    Style->ButtonHot             = UI_HEX(0xE4EEFA);
    Style->ButtonActive          = UI_HEX(0xC4D4E8);
    Style->Frame                 = UI_HEX(0xFFFFFF);
    Style->FrameHot              = UI_HEX(0xFFFFFF);
    Style->FrameActive           = UI_HEX(0xFFFFFF);
    Style->Selection             = UI_HEX(0xCFE0F7);
    Style->Highlight             = UI_HEX(0x3D7BD6);
    Style->HighlightText         = UI_HEX(0xFFFFFF);
    Style->Slider                = UI_HEX(0x2F6FC9);
    Style->SliderGrab            = UI_HEX(0x5A95E3);
    Style->CheckMark             = UI_HEX(0x1F9A1F);
    Style->Scrollbar             = UI_HEX(0xEDEDED);
    Style->ScrollbarGrab         = UI_HEX(0xE0E0E0);
    Style->ScrollbarGrabHot      = UI_HEX(0xE4EEFA);
    Style->ScrollbarGrabActive   = UI_HEX(0xC4D4E8);
    Style->Tooltip               = UI_HEX(0xFFFFE1);
    Style->TooltipBorder         = UI_HEX(0x767676);
    Style->Popup                 = UI_HEX(0xF7F7F7);
    Style->PopupBorder           = UI_HEX(0x5A6F8C);
    Style->ModalDim              = UiColor(0, 0, 0, 90);
    Style->TitleBar              = UI_HEX(0x2D68C8);
    Style->TitleBarActive        = UI_HEX(0x2D68C8);
    Style->TitleText             = UI_HEX(0xFFFFFF);
    Style->Header                = UI_HEX(0xE6E6E6);
    Style->HeaderHot             = UI_HEX(0xE4EEFA);
    Style->HeaderActive          = UI_HEX(0xC4D4E8);
    Style->Separator             = UI_HEX(0xC0C0C0);
    Style->Progress              = UI_HEX(0x3CB043);
    Style->ProgressBackground    = UI_HEX(0xFFFFFF);
    Style->Tab                   = UI_HEX(0xDCDCDC);
    Style->TabHot                = UI_HEX(0xE4EEFA);
    Style->TabActive             = UI_HEX(0xF2F2F2);
    Style->NavHighlight          = UI_HEX(0x3D7BD6);

    Style->WindowRounding        = 4.0f;
    Style->ChildRounding         = 3.0f;
    Style->FrameRounding         = 3.0f;
    Style->PopupRounding         = 4.0f;
    Style->ScrollbarRounding     = 3.0f;
    Style->GrabRounding          = 3.0f;
    Style->TabRounding           = 3.0f;
    Style->Gloss                 = 0.4f;
    Style->WindowBorderSize      = 1.0f;
    Style->ChildBorderSize       = 1.0f;
    Style->PopupBorderSize       = 1.0f;
    Style->FrameBorderSize       = 1.0f;
    Style->TooltipBorderSize     = 1.0f;

    Style->PanelPadding          = 8.0f;
    Style->ItemSpacing           = 4.0f;
    Style->FramePaddingX         = 6.0f;
    Style->FramePaddingY         = 3.0f;
    Style->FrameHeight           = 22.0f;
    Style->Indent                = 16.0f;
    Style->ScrollbarWidth        = 16.0f;
    Style->GrabMinSize           = 24.0f;
    Style->WindowPadding         = 8.0f;
    Style->WindowTitleHeight     = 24.0f;
    Style->TooltipDelay          = 0.35f;
}
