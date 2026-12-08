#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>

#include "engine.h"
#include "util.h"

#include <memory>
#include <sstream>

static std::unique_ptr<vc::Engine> gEngine;

@interface VCViewController : UIViewController <UITextFieldDelegate>
@property(nonatomic,strong) UILabel *statusLabel;
@property(nonatomic,strong) UITextView *peerTextView;
@property(nonatomic,strong) UITextField *messageField;
@property(nonatomic,strong) NSString *selectedGuid;
@property(nonatomic,strong) NSTimer *refreshTimer;
@end

@implementation VCViewController

- (UIButton *)button:(NSString *)title action:(SEL)selector {
    UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
    [button setTitle:title forState:UIControlStateNormal];
    button.titleLabel.font = [UIFont systemFontOfSize:16 weight:UIFontWeightSemibold];
    button.backgroundColor = [UIColor colorWithRed:0.13 green:0.31 blue:0.55 alpha:1];
    [button setTitleColor:UIColor.whiteColor forState:UIControlStateNormal];
    button.layer.cornerRadius = 10;
    button.contentEdgeInsets = UIEdgeInsetsMake(10, 14, 10, 14);
    [button addTarget:self action:selector forControlEvents:UIControlEventTouchUpInside];
    return button;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = [UIColor colorWithRed:0.035 green:0.065 blue:0.12 alpha:1];
    self.selectedGuid = @"";

    UIStackView *stack = [[UIStackView alloc] init];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 12;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[
        [stack.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor constant:18],
        [stack.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor constant:-18],
        [stack.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:18],
        [stack.bottomAnchor constraintLessThanOrEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor constant:-12]
    ]];

    UILabel *title = [[UILabel alloc] init];
    title.text = @"VoiceConnect P2P";
    title.textColor = UIColor.whiteColor;
    title.font = [UIFont systemFontOfSize:27 weight:UIFontWeightBold];
    [stack addArrangedSubview:title];

    self.statusLabel = [[UILabel alloc] init];
    self.statusLabel.text = @"Starting native C++ engine…";
    self.statusLabel.textColor = [UIColor colorWithWhite:0.75 alpha:1];
    self.statusLabel.numberOfLines = 0;
    [stack addArrangedSubview:self.statusLabel];

    UIStackView *actions = [[UIStackView alloc] init];
    actions.axis = UILayoutConstraintAxisHorizontal;
    actions.spacing = 8;
    [actions addArrangedSubview:[self button:@"Discover" action:@selector(discoverPeers)]];
    [actions addArrangedSubview:[self button:@"Choose peer / Call" action:@selector(choosePeer)]];
    [actions addArrangedSubview:[self button:@"End call" action:@selector(endCall)]];
    [stack addArrangedSubview:actions];

    UILabel *heading = [[UILabel alloc] init];
    heading.text = @"PEERS";
    heading.textColor = [UIColor colorWithRed:0.40 green:0.76 blue:1 alpha:1];
    heading.font = [UIFont systemFontOfSize:12 weight:UIFontWeightBold];
    [stack addArrangedSubview:heading];

    self.peerTextView = [[UITextView alloc] init];
    self.peerTextView.editable = NO;
    self.peerTextView.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06];
    self.peerTextView.textColor = UIColor.whiteColor;
    self.peerTextView.font = [UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    self.peerTextView.layer.cornerRadius = 10;
    [self.peerTextView.heightAnchor constraintGreaterThanOrEqualToConstant:180].active = YES;
    [stack addArrangedSubview:self.peerTextView];

    self.messageField = [[UITextField alloc] init];
    self.messageField.placeholder = @"Message selected peer";
    self.messageField.borderStyle = UITextBorderStyleRoundedRect;
    self.messageField.backgroundColor = UIColor.whiteColor;
    self.messageField.delegate = self;
    [stack addArrangedSubview:self.messageField];
    [stack addArrangedSubview:[self button:@"Send message" action:@selector(sendMessage)]];

    AVAudioSession *session = AVAudioSession.sharedInstance;
    [session requestRecordPermission:^(BOOL granted) {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (granted) {
                NSError *audioError = nil;
                [session setCategory:AVAudioSessionCategoryPlayAndRecord
                                mode:AVAudioSessionModeVoiceChat
                             options:AVAudioSessionCategoryOptionAllowBluetooth
                               error:&audioError];
                [session setActive:YES error:&audioError];
            }
            [self startEngine];
        });
    }];
}

- (void)startEngine {
    if (gEngine) return;
    NSArray<NSString *> *paths = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    if (paths.count) vc::setDataDir(paths.firstObject.UTF8String);
    gEngine = std::make_unique<vc::Engine>();
    std::string error;
    if (!gEngine->init(&error)) {
        self.statusLabel.text = [NSString stringWithFormat:@"Engine init failed: %s", error.c_str()];
        gEngine.reset();
        return;
    }
    gEngine->startServices();
    self.statusLabel.text = @"Native C++ engine started";
    [self refreshPeers];
    self.refreshTimer = [NSTimer scheduledTimerWithTimeInterval:2.0 target:self selector:@selector(refreshPeers) userInfo:nil repeats:YES];
}

- (void)discoverPeers {
    if (gEngine) gEngine->discoverNow();
    [self refreshPeers];
}

- (void)choosePeer {
    if (!gEngine) return;
    auto peers = gEngine->peers();
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"Select a peer" message:@"Choose a remembered or online peer" preferredStyle:UIAlertControllerStyleActionSheet];
    __weak VCViewController *weakSelf = self;
    for (const auto& peer : peers) {
        const std::string peerGuid = peer.guid;
        const bool isOnline = peer.online;
        NSString *guid = [NSString stringWithUTF8String:peerGuid.c_str()];
        NSString *name = [NSString stringWithUTF8String:peer.nickname.c_str()];
        NSString *label = [NSString stringWithFormat:@"%@%@", isOnline ? @"● " : @"○ ", name.length ? name : guid];
        [alert addAction:[UIAlertAction actionWithTitle:label style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            weakSelf.selectedGuid = guid;
            if (isOnline) {
                const bool ok = gEngine->callPeer(peerGuid);
                weakSelf.statusLabel.text = ok ? [NSString stringWithFormat:@"Calling %@", name] : @"Call could not be started";
            } else {
                weakSelf.statusLabel.text = [NSString stringWithFormat:@"Selected offline peer %@", name];
            }
        }]];
    }
    [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    if (alert.popoverPresentationController) alert.popoverPresentationController.sourceView = self.view;
    [self presentViewController:alert animated:YES completion:nil];
}

- (void)endCall { if (gEngine) gEngine->endCall(); }

- (void)sendMessage {
    if (!gEngine || self.selectedGuid.length == 0 || self.messageField.text.length == 0) {
        self.statusLabel.text = @"Choose a peer and enter a message first";
        return;
    }
    gEngine->sendText(self.messageField.text.UTF8String, self.selectedGuid.UTF8String);
    self.messageField.text = @"";
    [self.messageField resignFirstResponder];
    [self refreshPeers];
}

- (void)refreshPeers {
    if (!gEngine) return;
    const auto stats = gEngine->stats();
    const auto peers = gEngine->peers();
    self.statusLabel.text = [NSString stringWithFormat:@"%s · %d online / %d known · %s",
        stats.conn_state.c_str(), stats.peers_online, stats.peers_known, stats.local_ip.c_str()];
    std::ostringstream text;
    for (const auto& peer : peers) {
        text << (peer.online ? "● " : "○ ") << peer.nickname << "\n"
             << peer.ip << " · " << peer.guid << "\n\n";
    }
    if (peers.empty()) text << "No peers discovered yet. Tap Discover to search your LAN/bootstrap peers.";
    self.peerTextView.text = [NSString stringWithUTF8String:text.str().c_str()];
}

- (BOOL)textFieldShouldReturn:(UITextField *)textField {
    [self sendMessage];
    return YES;
}

- (void)dealloc {
    [self.refreshTimer invalidate];
}

@end

@interface VCAppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic,strong) UIWindow *window;
@end

@implementation VCAppDelegate
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)launchOptions {
    self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.rootViewController = [[VCViewController alloc] init];
    [self.window makeKeyAndVisible];
    return YES;
}
- (void)applicationWillTerminate:(UIApplication *)application {
    if (gEngine) { gEngine->shutdown(); gEngine.reset(); }
}
@end

int main(int argc, char *argv[]) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass([VCAppDelegate class]));
    }
}
