#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include "overlay_ui.h"

using namespace disco;

namespace {

NSColor* ColorBgDark()      { return [NSColor colorWithSRGBRed:0.09 green:0.10 blue:0.12 alpha:0.95]; }
NSColor* ColorCardBg()      { return [NSColor colorWithSRGBRed:0.14 green:0.15 blue:0.18 alpha:0.95]; }
NSColor* ColorCardActive()  { return [NSColor colorWithSRGBRed:0.21 green:0.18 blue:0.12 alpha:0.98]; }
NSColor* ColorAmber()       { return [NSColor colorWithSRGBRed:0.86 green:0.62 blue:0.26 alpha:1.0]; }
NSColor* ColorBorder()      { return [NSColor colorWithSRGBRed:0.26 green:0.28 blue:0.32 alpha:0.85]; }
NSColor* ColorTextPrimary() { return [NSColor colorWithSRGBRed:0.94 green:0.93 blue:0.90 alpha:1.0]; }
NSColor* ColorTextMuted()   { return [NSColor colorWithSRGBRed:0.62 green:0.64 blue:0.68 alpha:1.0]; }

static NSString* ToNS(const std::string& s) {
    return [NSString stringWithUTF8String:s.c_str()] ?: @"";
}

} // namespace

// Flipped view so scroll content lays out top-to-bottom naturally
@interface DiscoFlippedView : NSView
@end
@implementation DiscoFlippedView
- (BOOL)isFlipped { return YES; }
@end

// Styled clickable hotkey button
@interface DiscoHotkeyButton : NSButton
@property (nonatomic, copy) NSString* targetId;
@property (nonatomic, copy) NSString* targetLabel;
@property (nonatomic, assign) BOOL recording;
@end

@implementation DiscoHotkeyButton
- (void)updateStyleWithTitle:(NSString*)title bound:(BOOL)bound recording:(BOOL)recording {
    self.recording = recording;
    self.wantsLayer = YES;
    self.bordered = NO;
    self.layer.cornerRadius = 5.0;
    self.layer.borderWidth = 1.0;

    NSColor* bgColor;
    NSColor* borderColor;
    NSColor* textColor;

    if (recording) {
        bgColor = [NSColor colorWithSRGBRed:0.42 green:0.28 blue:0.09 alpha:1.0];
        borderColor = ColorAmber();
        textColor = [NSColor whiteColor];
        title = @"请按键…";
    } else if (bound) {
        bgColor = [NSColor colorWithSRGBRed:0.19 green:0.21 blue:0.26 alpha:1.0];
        borderColor = [NSColor colorWithSRGBRed:0.36 green:0.40 blue:0.48 alpha:0.9];
        textColor = ColorTextPrimary();
    } else {
        bgColor = [NSColor colorWithSRGBRed:0.12 green:0.13 blue:0.16 alpha:0.9];
        borderColor = ColorBorder();
        textColor = ColorTextMuted();
    }

    self.layer.backgroundColor = bgColor.CGColor;
    self.layer.borderColor = borderColor.CGColor;

    NSMutableParagraphStyle* ps = [[NSMutableParagraphStyle alloc] init];
    ps.alignment = NSTextAlignmentCenter;
    NSDictionary* attrs = @{
        NSFontAttributeName: [NSFont monospacedSystemFontOfSize:12 weight:recording || bound ? NSFontWeightSemibold : NSFontWeightRegular],
        NSForegroundColorAttributeName: textColor,
        NSParagraphStyleAttributeName: ps
    };
    self.attributedTitle = [[NSAttributedString alloc] initWithString:title ?: @"" attributes:attrs];
}
@end

@interface DiscoActionButton : NSButton
@property (nonatomic, copy) NSString* payload;
@end
@implementation DiscoActionButton
@end

@interface DiscoOverlayController : NSObject <NSWindowDelegate>
@property (nonatomic, strong) NSPanel* settingsPanel;
@property (nonatomic, strong) NSPanel* toastPanel;
@property (nonatomic, strong) NSTextField* toastTitleLabel;
@property (nonatomic, strong) NSTextField* toastSubLabel;
@property (nonatomic, strong) NSTimer* toastHideTimer;

@property (nonatomic, strong) NSTextField* currentLangBadge;
@property (nonatomic, strong) NSTextField* statusBanner;
@property (nonatomic, strong) DiscoHotkeyButton* panelKeyBtn;
@property (nonatomic, strong) DiscoHotkeyButton* prevKeyBtn;
@property (nonatomic, strong) DiscoHotkeyButton* nextKeyBtn;
@property (nonatomic, strong) NSButton* toastToggleCheck;
@property (nonatomic, strong) NSScrollView* langScrollView;
@property (nonatomic, strong) DiscoFlippedView* langListContainer;

@property (nonatomic, weak) NSWindow* previousGameWindow;
@property (nonatomic, copy) NSString* recordingTargetId;
@property (nonatomic, copy) NSString* recordingTargetLabel;
@property (nonatomic, copy) NSString* statusMessage;
@end

static DiscoOverlayController* g_ctrl = nil;
static std::function<void(const std::string&)> g_onSwitch;
static std::function<void()> g_onConfigChanged;

static NSButton* MakeStyledSmallButton(NSString* title, NSRect frame, id target, SEL action, BOOL accent) {
    DiscoActionButton* btn = [[DiscoActionButton alloc] initWithFrame:frame];
    btn.wantsLayer = YES;
    btn.bordered = NO;
    btn.target = target;
    btn.action = action;
    btn.layer.cornerRadius = 5.0;
    btn.layer.borderWidth = 1.0;
    if (accent) {
        btn.layer.backgroundColor = [NSColor colorWithSRGBRed:0.32 green:0.23 blue:0.10 alpha:1.0].CGColor;
        btn.layer.borderColor = ColorAmber().CGColor;
    } else {
        btn.layer.backgroundColor = [NSColor colorWithSRGBRed:0.18 green:0.19 blue:0.23 alpha:1.0].CGColor;
        btn.layer.borderColor = ColorBorder().CGColor;
    }
    NSMutableParagraphStyle* ps = [[NSMutableParagraphStyle alloc] init];
    ps.alignment = NSTextAlignmentCenter;
    NSDictionary* attrs = @{
        NSFontAttributeName: [NSFont systemFontOfSize:11.5 weight:NSFontWeightMedium],
        NSForegroundColorAttributeName: accent ? ColorAmber() : ColorTextPrimary(),
        NSParagraphStyleAttributeName: ps
    };
    btn.attributedTitle = [[NSAttributedString alloc] initWithString:title attributes:attrs];
    return btn;
}

static NSTextField* MakeLabel(NSString* text, NSRect frame, CGFloat size, NSFontWeight weight, NSColor* color) {
    NSTextField* tf = [[NSTextField alloc] initWithFrame:frame];
    tf.stringValue = text ?: @"";
    tf.font = [NSFont systemFontOfSize:size weight:weight];
    tf.textColor = color;
    tf.backgroundColor = [NSColor clearColor];
    tf.bezeled = NO;
    tf.editable = NO;
    tf.selectable = NO;
    tf.lineBreakMode = NSLineBreakByTruncatingTail;
    return tf;
}

@implementation DiscoOverlayController

- (NSScreen*)preferredScreen {
    NSWindow* keyWin = [NSApp mainWindow] ?: [NSApp keyWindow];
    if (keyWin && keyWin != self.settingsPanel && keyWin != self.toastPanel && keyWin.screen) {
        return keyWin.screen;
    }
    return [NSScreen mainScreen] ?: NSScreen.screens.firstObject;
}

- (void)ensureToastPanel {
    if (self.toastPanel) return;

    NSRect frame = NSMakeRect(0, 0, 260, 58);
    NSPanel* panel = [[NSPanel alloc] initWithContentRect:frame
                                                styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    panel.opaque = NO;
    panel.backgroundColor = [NSColor clearColor];
    panel.hasShadow = YES;
    panel.ignoresMouseEvents = YES;
    panel.hidesOnDeactivate = NO;
    panel.level = NSStatusWindowLevel + 1;
    panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                               NSWindowCollectionBehaviorFullScreenAuxiliary |
                               NSWindowCollectionBehaviorIgnoresCycle;

    NSView* content = [[NSView alloc] initWithFrame:frame];
    content.wantsLayer = YES;
    content.layer.backgroundColor = [NSColor colorWithSRGBRed:0.08 green:0.09 blue:0.11 alpha:0.90].CGColor;
    content.layer.cornerRadius = 8.0;
    content.layer.borderColor = [NSColor colorWithSRGBRed:0.86 green:0.62 blue:0.26 alpha:0.65].CGColor;
    content.layer.borderWidth = 1.0;

    // Warm amber accent bar on left
    NSView* bar = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 4, frame.size.height)];
    bar.wantsLayer = YES;
    bar.layer.backgroundColor = ColorAmber().CGColor;
    [content addSubview:bar];

    self.toastSubLabel = MakeLabel(@"语言切换", NSMakeRect(16, 34, 232, 16), 10.5, NSFontWeightMedium, ColorAmber());
    self.toastTitleLabel = MakeLabel(@"", NSMakeRect(16, 10, 232, 24), 16.0, NSFontWeightBold, ColorTextPrimary());
    [content addSubview:self.toastSubLabel];
    [content addSubview:self.toastTitleLabel];

    panel.contentView = content;
    self.toastPanel = panel;
}

- (void)showToastWithTitle:(NSString*)title subtitle:(NSString*)subtitle {
    [self ensureToastPanel];
    self.toastTitleLabel.stringValue = title ?: @"";
    self.toastSubLabel.stringValue = (subtitle.length > 0) ? subtitle : @"当前语言";

    NSScreen* screen = [self preferredScreen];
    NSRect vis = screen ? screen.frame : NSMakeRect(0, 0, 1440, 900);
    CGFloat w = 260, h = 58;
    NSRect targetFrame = NSMakeRect(NSMaxX(vis) - w - 28, NSMaxY(vis) - h - 44, w, h);
    [self.toastPanel setFrame:targetFrame display:YES];

    [self.toastHideTimer invalidate];
    self.toastHideTimer = nil;

    self.toastPanel.alphaValue = 0.0;
    [self.toastPanel orderFrontRegardless];

    [NSAnimationContext runAnimationGroup:^(NSAnimationContext* ctx) {
        ctx.duration = 0.14;
        self.toastPanel.animator.alphaValue = 1.0;
    } completionHandler:nil];

    self.toastHideTimer = [NSTimer scheduledTimerWithTimeInterval:1.6
                                                           target:self
                                                         selector:@selector(fadeOutToast)
                                                         userInfo:nil
                                                          repeats:NO];
}

- (void)fadeOutToast {
    [self.toastHideTimer invalidate];
    self.toastHideTimer = nil;
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext* ctx) {
        ctx.duration = 0.35;
        self.toastPanel.animator.alphaValue = 0.0;
    } completionHandler:^{
        if (self.toastPanel.alphaValue < 0.05) {
            [self.toastPanel orderOut:nil];
        }
    }];
}

- (void)ensureSettingsPanel {
    if (self.settingsPanel) return;

    CGFloat W = 560, H = 620;
    NSPanel* panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, W, H)
                                                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskUtilityWindow
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    panel.title = @"极乐迪斯科 · 多语言快捷键设置";
    panel.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    panel.opaque = NO;
    panel.backgroundColor = ColorBgDark();
    panel.hidesOnDeactivate = NO;
    panel.floatingPanel = YES;
    panel.level = NSStatusWindowLevel;
    panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                               NSWindowCollectionBehaviorFullScreenAuxiliary;
    panel.delegate = self;

    DiscoFlippedView* root = [[DiscoFlippedView alloc] initWithFrame:NSMakeRect(0, 0, W, H)];
    root.wantsLayer = YES;
    root.layer.backgroundColor = ColorBgDark().CGColor;

    // Top Header
    NSTextField* titleLbl = MakeLabel(@"多语言快速切换", NSMakeRect(20, 14, 240, 24), 17, NSFontWeightBold, ColorTextPrimary());
    [root addSubview:titleLbl];

    self.currentLangBadge = MakeLabel(@"当前: —", NSMakeRect(W - 240, 16, 220, 22), 12.5, NSFontWeightSemibold, ColorAmber());
    self.currentLangBadge.alignment = NSTextAlignmentRight;
    [root addSubview:self.currentLangBadge];

    // Status Banner
    self.statusBanner = MakeLabel(@"点击任意快捷键按钮开始录制 · Esc 取消 · Delete 清除绑定",
                                  NSMakeRect(20, 42, W - 40, 20), 11.5, NSFontWeightRegular, ColorTextMuted());
    [root addSubview:self.statusBanner];

    // Global Controls Card
    DiscoFlippedView* globalCard = [[DiscoFlippedView alloc] initWithFrame:NSMakeRect(20, 70, W - 40, 118)];
    globalCard.wantsLayer = YES;
    globalCard.layer.backgroundColor = ColorCardBg().CGColor;
    globalCard.layer.cornerRadius = 8.0;
    globalCard.layer.borderColor = ColorBorder().CGColor;
    globalCard.layer.borderWidth = 1.0;

    auto addGlobalRow = ^(CGFloat y, NSString* title, NSString* tid, DiscoHotkeyButton** outBtn) {
        NSTextField* lbl = MakeLabel(title, NSMakeRect(14, y + 4, 240, 20), 12.5, NSFontWeightMedium, ColorTextPrimary());
        [globalCard addSubview:lbl];

        DiscoHotkeyButton* btn = [[DiscoHotkeyButton alloc] initWithFrame:NSMakeRect(W - 40 - 154, y, 140, 26)];
        btn.targetId = tid;
        btn.targetLabel = title;
        btn.target = self;
        btn.action = @selector(onHotkeyButtonClicked:);
        [globalCard addSubview:btn];
        *outBtn = btn;
    };

    DiscoHotkeyButton* b1 = nil;
    DiscoHotkeyButton* b2 = nil;
    DiscoHotkeyButton* b3 = nil;
    addGlobalRow(10,  @"呼出 / 隐藏本设置面板", @"__panel__", &b1);
    addGlobalRow(42,  @"循环切换：上一个语言",  @"__prev__",  &b2);
    addGlobalRow(74,  @"循环切换：下一个语言",  @"__next__",  &b3);
    self.panelKeyBtn = b1;
    self.prevKeyBtn  = b2;
    self.nextKeyBtn  = b3;

    [root addSubview:globalCard];

    // Section bar above languages
    NSTextField* secTitle = MakeLabel(@"所有支持的语言（勾选加入循环 · 绑定直达键）",
                                      NSMakeRect(20, 200, 310, 20), 12.5, NSFontWeightSemibold, ColorTextPrimary());
    [root addSubview:secTitle];

    NSButton* selectAllBtn = MakeStyledSmallButton(@"全选循环", NSMakeRect(W - 188, 197, 78, 24), self, @selector(onSelectAllCycle:), NO);
    NSButton* selectNoneBtn = MakeStyledSmallButton(@"全不选", NSMakeRect(W - 102, 197, 82, 24), self, @selector(onSelectNoneCycle:), NO);
    [root addSubview:selectAllBtn];
    [root addSubview:selectNoneBtn];

    // Language ScrollView
    NSScrollView* scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(20, 228, W - 40, 314)];
    scroll.hasVerticalScroller = YES;
    scroll.autohidesScrollers = YES;
    scroll.drawsBackground = NO;
    scroll.wantsLayer = YES;
    scroll.layer.cornerRadius = 8.0;
    scroll.layer.borderColor = ColorBorder().CGColor;
    scroll.layer.borderWidth = 1.0;

    self.langListContainer = [[DiscoFlippedView alloc] initWithFrame:NSMakeRect(0, 0, W - 42, 314)];
    scroll.documentView = self.langListContainer;
    self.langScrollView = scroll;
    [root addSubview:scroll];

    // Bottom Bar
    self.toastToggleCheck = [NSButton checkboxWithTitle:@"切换语言时显示右上角提示"
                                                 target:self
                                                 action:@selector(onToastToggleChanged:)];
    self.toastToggleCheck.frame = NSMakeRect(20, 554, 210, 20);
    self.toastToggleCheck.font = [NSFont systemFontOfSize:12];
    [root addSubview:self.toastToggleCheck];

    NSButton* openDirBtn = MakeStyledSmallButton(@"配置目录", NSMakeRect(W - 266, 552, 76, 26), self, @selector(onOpenConfigDir:), NO);
    NSButton* resetBtn   = MakeStyledSmallButton(@"恢复默认", NSMakeRect(W - 182, 552, 76, 26), self, @selector(onResetDefaults:), NO);
    NSButton* closeBtn   = MakeStyledSmallButton(@"关闭",     NSMakeRect(W - 98,  552, 78, 26), self, @selector(onCloseClicked:), YES);
    [root addSubview:openDirBtn];
    [root addSubview:resetBtn];
    [root addSubview:closeBtn];

    NSTextField* tipLbl = MakeLabel(@"原版 L 键双语切换保持可用 · 设置自动保存",
                                    NSMakeRect(20, 588, W - 40, 18), 11, NSFontWeightRegular, ColorTextMuted());
    [root addSubview:tipLbl];

    panel.contentView = root;
    self.settingsPanel = panel;
}

- (void)rebuildLanguageRows {
    if (!self.settingsPanel) return;

    const auto& cfg = ConfigManager::Instance().Config();
    auto langs = DiscoBridge::Instance().GetSupportedLanguages();
    std::string currentLang = DiscoBridge::Instance().GetCurrentLanguageName();

    self.currentLangBadge.stringValue = [NSString stringWithFormat:@"当前: %@",
        ToNS(currentLang.empty() ? "—" : DiscoBridge::Instance().GetDisplayNameFor(currentLang))];

    if (self.recordingTargetId.length > 0) {
        self.statusBanner.textColor = ColorAmber();
        self.statusBanner.stringValue = [NSString stringWithFormat:@"正在录制「%@」的快捷键 — 请按下新键（Esc 取消，Delete 清除）",
            self.recordingTargetLabel ?: @""];
    } else if (self.statusMessage.length > 0) {
        self.statusBanner.textColor = ColorAmber();
        self.statusBanner.stringValue = self.statusMessage;
    } else {
        self.statusBanner.textColor = ColorTextMuted();
        self.statusBanner.stringValue = @"点击任意快捷键按钮开始录制 · Esc 取消 · Delete 清除绑定";
    }

    auto isRec = ^(NSString* tid) {
        return self.recordingTargetId != nil && [self.recordingTargetId isEqualToString:tid];
    };

    [self.panelKeyBtn updateStyleWithTitle:ToNS(KeyComboToString(cfg.togglePanelKey))
                                     bound:cfg.togglePanelKey.IsBound()
                                 recording:isRec(@"__panel__")];
    [self.prevKeyBtn updateStyleWithTitle:ToNS(KeyComboToString(cfg.cyclePrevKey))
                                    bound:cfg.cyclePrevKey.IsBound()
                                recording:isRec(@"__prev__")];
    [self.nextKeyBtn updateStyleWithTitle:ToNS(KeyComboToString(cfg.cycleNextKey))
                                    bound:cfg.cycleNextKey.IsBound()
                                recording:isRec(@"__next__")];

    self.toastToggleCheck.state = cfg.showToast ? NSControlStateValueOn : NSControlStateValueOff;

    // Rebuild language rows
    for (NSView* sub in [self.langListContainer.subviews copy]) {
        [sub removeFromSuperview];
    }

    CGFloat rowH = 38.0;
    CGFloat contentW = self.langScrollView.frame.size.width - 2;
    CGFloat totalH = MAX(self.langScrollView.frame.size.height, langs.size() * rowH + 8);
    self.langListContainer.frame = NSMakeRect(0, 0, contentW, totalH);

    for (size_t i = 0; i < langs.size(); ++i) {
        const auto& lang = langs[i];
        BOOL isCurrent = (lang.englishName == currentLang);
        CGFloat y = 4.0 + i * rowH;

        DiscoFlippedView* row = [[DiscoFlippedView alloc] initWithFrame:NSMakeRect(4, y, contentW - 18, rowH - 4)];
        row.wantsLayer = YES;
        row.layer.cornerRadius = 6.0;
        row.layer.backgroundColor = (isCurrent ? ColorCardActive() : ColorCardBg()).CGColor;
        if (isCurrent) {
            row.layer.borderWidth = 1.0;
            row.layer.borderColor = ColorAmber().CGColor;
        }

        // Cycle checkbox
        DiscoActionButton* chk = [[DiscoActionButton alloc] initWithFrame:NSMakeRect(10, 7, 22, 20)];
        [chk setButtonType:NSButtonTypeSwitch];
        chk.title = @"";
        chk.payload = ToNS(lang.englishName);
        chk.state = cfg.cycleLanguages.count(lang.englishName) ? NSControlStateValueOn : NSControlStateValueOff;
        chk.target = self;
        chk.action = @selector(onCycleCheckboxChanged:);
        [row addSubview:chk];

        // Display name + English name
        NSString* nameText = ToNS(lang.displayName);
        if (lang.displayName != lang.englishName) {
            nameText = [NSString stringWithFormat:@"%@  (%@)", ToNS(lang.displayName), ToNS(lang.englishName)];
        }
        if (isCurrent) {
            nameText = [NSString stringWithFormat:@"● %@", nameText];
        }
        NSTextField* nameLbl = MakeLabel(nameText,
                                         NSMakeRect(36, 8, 224, 19),
                                         12.5,
                                         isCurrent ? NSFontWeightBold : NSFontWeightRegular,
                                         isCurrent ? ColorAmber() : ColorTextPrimary());
        [row addSubview:nameLbl];

        // Hotkey button
        NSString* tid = [NSString stringWithFormat:@"lang:%@", ToNS(lang.englishName)];
        KeyCombo combo{};
        auto it = cfg.languageHotkeys.find(lang.englishName);
        if (it != cfg.languageHotkeys.end()) combo = it->second;

        DiscoHotkeyButton* hkBtn = [[DiscoHotkeyButton alloc] initWithFrame:NSMakeRect(row.frame.size.width - 216, 4, 140, 26)];
        hkBtn.targetId = tid;
        hkBtn.targetLabel = ToNS(lang.displayName);
        hkBtn.target = self;
        hkBtn.action = @selector(onHotkeyButtonClicked:);
        [hkBtn updateStyleWithTitle:ToNS(KeyComboToString(combo))
                              bound:combo.IsBound()
                          recording:isRec(tid)];
        [row addSubview:hkBtn];

        // Switch Now button
        DiscoActionButton* swBtn = (DiscoActionButton*)MakeStyledSmallButton(
            isCurrent ? @"使用中" : @"切换",
            NSMakeRect(row.frame.size.width - 68, 4, 60, 26),
            self,
            @selector(onSwitchNowClicked:),
            !isCurrent);
        swBtn.payload = ToNS(lang.englishName);
        swBtn.enabled = !isCurrent;
        [row addSubview:swBtn];

        [self.langListContainer addSubview:row];
    }
}

- (void)showPanel {
    [self ensureSettingsPanel];
    self.statusMessage = nil;
    self.recordingTargetId = nil;
    self.recordingTargetLabel = nil;

    NSWindow* cur = [NSApp keyWindow];
    if (cur && cur != self.settingsPanel && cur != self.toastPanel) {
        self.previousGameWindow = cur;
    }

    [self rebuildLanguageRows];

    NSScreen* screen = [self preferredScreen];
    if (screen) {
        NSRect sf = screen.frame;
        NSRect pf = self.settingsPanel.frame;
        NSPoint origin = NSMakePoint(NSMidX(sf) - pf.size.width / 2.0,
                                     NSMidY(sf) - pf.size.height / 2.0);
        [self.settingsPanel setFrameOrigin:origin];
    }

    [self.settingsPanel makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}

- (void)hidePanel {
    self.recordingTargetId = nil;
    self.recordingTargetLabel = nil;
    if (self.settingsPanel) {
        [self.settingsPanel orderOut:nil];
    }
    if (self.previousGameWindow) {
        [self.previousGameWindow makeKeyAndOrderFront:nil];
    }
}

- (void)windowWillClose:(NSNotification*)notification {
    self.recordingTargetId = nil;
    self.recordingTargetLabel = nil;
    if (self.previousGameWindow) {
        [self.previousGameWindow makeKeyAndOrderFront:nil];
    }
}

- (void)onHotkeyButtonClicked:(DiscoHotkeyButton*)sender {
    if (self.recordingTargetId && [self.recordingTargetId isEqualToString:sender.targetId]) {
        self.recordingTargetId = nil;
        self.recordingTargetLabel = nil;
    } else {
        self.recordingTargetId = sender.targetId;
        self.recordingTargetLabel = sender.targetLabel;
        self.statusMessage = nil;
    }
    [self rebuildLanguageRows];
}

- (void)onSwitchNowClicked:(DiscoActionButton*)sender {
    if (!sender.payload) return;
    std::string eng([sender.payload UTF8String]);
    self.recordingTargetId = nil;
    if (g_onSwitch) {
        g_onSwitch(eng);
    }
    // Refresh badge slightly after smooth switch starts/completes
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.45 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        [self rebuildLanguageRows];
    });
}

- (void)onCycleCheckboxChanged:(DiscoActionButton*)sender {
    if (!sender.payload) return;
    std::string eng([sender.payload UTF8String]);
    auto& set = ConfigManager::Instance().Config().cycleLanguages;
    if (sender.state == NSControlStateValueOn) {
        set.insert(eng);
    } else {
        set.erase(eng);
    }
    ConfigManager::Instance().Save();
    if (g_onConfigChanged) g_onConfigChanged();
}

- (void)onSelectAllCycle:(id)sender {
    auto langs = DiscoBridge::Instance().GetSupportedLanguages();
    auto& set = ConfigManager::Instance().Config().cycleLanguages;
    set.clear();
    for (const auto& l : langs) set.insert(l.englishName);
    ConfigManager::Instance().Save();
    [self rebuildLanguageRows];
}

- (void)onSelectNoneCycle:(id)sender {
    ConfigManager::Instance().Config().cycleLanguages.clear();
    ConfigManager::Instance().Save();
    [self rebuildLanguageRows];
}

- (void)onToastToggleChanged:(NSButton*)sender {
    ConfigManager::Instance().Config().showToast = (sender.state == NSControlStateValueOn);
    ConfigManager::Instance().Save();
}

- (void)onOpenConfigDir:(id)sender {
    NSString* dir = ToNS(GetSupportDirPath());
    [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:dir]];
}

- (void)onResetDefaults:(id)sender {
    self.recordingTargetId = nil;
    ConfigManager::Instance().ResetDefaults(DiscoBridge::Instance().GetSupportedLanguages());
    self.statusMessage = @"已恢复默认快捷键配置";
    [self rebuildLanguageRows];
}

- (void)onCloseClicked:(id)sender {
    [self hidePanel];
}

@end

static DiscoOverlayController* EnsureController() {
    if (!g_ctrl) {
        g_ctrl = [[DiscoOverlayController alloc] init];
    }
    return g_ctrl;
}

namespace disco {

OverlayUI& OverlayUI::Instance() {
    static OverlayUI inst;
    return inst;
}

void OverlayUI::SetOnSwitchRequested(std::function<void(const std::string&)> cb) {
    g_onSwitch = std::move(cb);
}

void OverlayUI::SetOnConfigChanged(std::function<void()> cb) {
    g_onConfigChanged = std::move(cb);
}

bool OverlayUI::IsSettingsPanelVisible() const {
    return g_ctrl && g_ctrl.settingsPanel && g_ctrl.settingsPanel.isVisible;
}

void OverlayUI::ShowSettingsPanel() {
    [EnsureController() showPanel];
}

void OverlayUI::HideSettingsPanel() {
    if (g_ctrl) [g_ctrl hidePanel];
}

void OverlayUI::ToggleSettingsPanel() {
    if (IsSettingsPanelVisible()) {
        HideSettingsPanel();
    } else {
        ShowSettingsPanel();
    }
}

bool OverlayUI::IsRecordingKey() const {
    return g_ctrl && g_ctrl.recordingTargetId.length > 0 && IsSettingsPanelVisible();
}

std::string OverlayUI::GetRecordingTargetId() const {
    if (!IsRecordingKey()) return "";
    return std::string([g_ctrl.recordingTargetId UTF8String]);
}

void OverlayUI::StartRecording(const std::string& targetId, const std::string& targetDisplayName) {
    auto* c = EnsureController();
    c.recordingTargetId = ToNS(targetId);
    c.recordingTargetLabel = ToNS(targetDisplayName);
    c.statusMessage = nil;
    [c rebuildLanguageRows];
}

void OverlayUI::CancelRecording() {
    if (!g_ctrl) return;
    g_ctrl.recordingTargetId = nil;
    g_ctrl.recordingTargetLabel = nil;
    g_ctrl.statusMessage = @"已取消录制";
    [g_ctrl rebuildLanguageRows];
}

void OverlayUI::CompleteRecording(const KeyCombo& combo) {
    if (!IsRecordingKey()) return;
    std::string tid([g_ctrl.recordingTargetId UTF8String]);
    std::string tlabel([g_ctrl.recordingTargetLabel UTF8String]);
    g_ctrl.recordingTargetId = nil;
    g_ctrl.recordingTargetLabel = nil;

    auto langs = DiscoBridge::Instance().GetSupportedLanguages();
    std::string conflict = ConfigManager::Instance().SetBinding(tid, combo, langs);
    if (!combo.IsBound()) {
        g_ctrl.statusMessage = [NSString stringWithFormat:@"已清除「%@」的快捷键", ToNS(tlabel)];
    } else if (!conflict.empty()) {
        g_ctrl.statusMessage = [NSString stringWithFormat:@"已绑定 %@ →「%@」（原「%@」的绑定已自动解除）",
            ToNS(KeyComboToString(combo)), ToNS(tlabel), ToNS(conflict)];
    } else {
        g_ctrl.statusMessage = [NSString stringWithFormat:@"已绑定 %@ →「%@」",
            ToNS(KeyComboToString(combo)), ToNS(tlabel)];
    }
    [g_ctrl rebuildLanguageRows];
}

void OverlayUI::RefreshPanel() {
    if (g_ctrl && g_ctrl.settingsPanel && g_ctrl.settingsPanel.isVisible) {
        [g_ctrl rebuildLanguageRows];
    }
}

void OverlayUI::ShowToast(const std::string& title, const std::string& subtitle) {
    if (!ConfigManager::Instance().Config().showToast) return;
    [EnsureController() showToastWithTitle:ToNS(title) subtitle:ToNS(subtitle)];
}

} // namespace disco
