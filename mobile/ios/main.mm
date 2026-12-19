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
@property(nonatomic,strong) UITextView *chatTextView;
@property(nonatomic,strong) UIImageView *selectedAvatarView;
@property(nonatomic,strong) UITextField *messageField;
@property(nonatomic,strong) NSString *selectedGuid;
@property(nonatomic,strong) UIButton *avatarButton;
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
    self.avatarButton = [self button:@"🎙️" action:@selector(chooseAvatar)];
    [actions addArrangedSubview:self.avatarButton];
    [actions addArrangedSubview:[self button:@"Discover" action:@selector(discoverPeers)]];
    [actions addArrangedSubview:[self button:@"Group chat" action:@selector(showGroupChat)]];
    [actions addArrangedSubview:[self button:@"Choose peer / Call" action:@selector(choosePeer)]];
    [actions addArrangedSubview:[self button:@"Group call" action:@selector(groupCall)]];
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
    self.selectedAvatarView = [[UIImageView alloc] init];
    self.selectedAvatarView.contentMode = UIViewContentModeScaleAspectFit;
    self.selectedAvatarView.layer.cornerRadius = 24;
    self.selectedAvatarView.clipsToBounds = YES;
    [self.selectedAvatarView.widthAnchor constraintEqualToConstant:52].active = YES;
    [self.selectedAvatarView.heightAnchor constraintEqualToConstant:52].active = YES;
    [stack addArrangedSubview:self.selectedAvatarView];

    UILabel *chatHeading = [[UILabel alloc] init];
    chatHeading.text = @"CONVERSATION";
    chatHeading.textColor = [UIColor colorWithRed:0.40 green:0.76 blue:1 alpha:1];
    chatHeading.font = [UIFont systemFontOfSize:12 weight:UIFontWeightBold];
    [stack addArrangedSubview:chatHeading];
    self.chatTextView = [[UITextView alloc] init];
    self.chatTextView.editable = NO;
    self.chatTextView.backgroundColor = [UIColor colorWithWhite:1 alpha:0.04];
    self.chatTextView.textColor = UIColor.whiteColor;
    self.chatTextView.font = [UIFont systemFontOfSize:13];
    self.chatTextView.layer.cornerRadius = 10;
    [self.chatTextView.heightAnchor constraintEqualToConstant:110].active = YES;
    [stack addArrangedSubview:self.chatTextView];

    self.messageField = [[UITextField alloc] init];
    self.messageField.placeholder = @"Message selected peer";
    self.messageField.borderStyle = UITextBorderStyleRoundedRect;
    self.messageField.backgroundColor = UIColor.whiteColor;
    self.messageField.delegate = self;
    [stack addArrangedSubview:self.messageField];
    UIStackView *emojiRow = [[UIStackView alloc] init];
    emojiRow.axis = UILayoutConstraintAxisHorizontal;
    emojiRow.spacing = 6;
    for (NSString *emoji in @[@"😊", @"❤️", @"👍", @"🎉", @"✨", @"😂"]) {
        UIButton *emojiButton = [self button:emoji action:@selector(insertEmoji:)];
        [emojiRow addArrangedSubview:emojiButton];
    }
    [stack addArrangedSubview:emojiRow];
    [stack addArrangedSubview:[self button:@"Send message" action:@selector(sendMessage)]];
    [stack addArrangedSubview:[self button:@"Send to group / room" action:@selector(sendGroupMessage)]];

    AVAudioSession *session = AVAudioSession.sharedInstance;
    [session requestRecordPermission:^(BOOL granted) {
        dispatch_async(dispatch_get_main_queue(), ^{ [self startEngine]; });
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


- (void)chooseAvatar {
    NSArray<NSString *> *choices = @[@"🎙️", @"🌟", @"🦊", @"🐼", @"🦉", @"🐬", @"🌙", @"🔥", @"🌿", @"🚀", @"💎", @"🎧"];
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"Choose your VoiceConnect avatar"
        message:@"The selected avatar is stored in your local profile and shared through the existing peer-avatar exchange."
        preferredStyle:UIAlertControllerStyleActionSheet];
    __weak VCViewController *weakSelf = self;
    for (NSString *emoji in choices) {
        [alert addAction:[UIAlertAction actionWithTitle:emoji style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            VCViewController *strongSelf = weakSelf;
            if (!strongSelf || !gEngine) return;
            UIGraphicsBeginImageContextWithOptions(CGSizeMake(128, 128), YES, 1.0);
            [[UIColor colorWithRed:0.07 green:0.24 blue:0.47 alpha:1] setFill];
            UIRectFill(CGRectMake(0, 0, 128, 128));
            [emoji drawAtPoint:CGPointMake(24, 27) withAttributes:@{NSFontAttributeName:[UIFont systemFontOfSize:76]}];
            UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
            UIGraphicsEndImageContext();
            NSData *png = UIImagePNGRepresentation(image);
            vc::Account *account = gEngine->store().activeAccount();
            if (account && png) {
                account->avatar_b64 = [[png base64EncodedStringWithOptions:0] UTF8String];
                gEngine->store().saveAccounts();
                [strongSelf.avatarButton setTitle:emoji forState:UIControlStateNormal];
                strongSelf.statusLabel.text = @"Profile avatar saved.";
            }
        }]];
    }
    [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    if (alert.popoverPresentationController) alert.popoverPresentationController.sourceView = self.view;
    [self presentViewController:alert animated:YES completion:nil];
}

- (void)insertEmoji:(UIButton *)sender {
    if (sender.currentTitle.length == 0) return;
    self.messageField.text = [self.messageField.text stringByAppendingString:sender.currentTitle];
    [self.messageField becomeFirstResponder];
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
        NSString *guid = [NSString stringWithUTF8String:peer.guid.c_str()];
        NSString *name = [NSString stringWithUTF8String:peer.nickname.c_str()];
        NSString *label = [NSString stringWithFormat:@"%@%@", peer.online ? @"● " : @"○ ", name.length ? name : guid];
        [alert addAction:[UIAlertAction actionWithTitle:label style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            weakSelf.selectedGuid = guid;
            if (!peer.avatar_b64.empty()) {
                NSString *encoded = [NSString stringWithUTF8String:peer.avatar_b64.c_str()];
                NSData *avatarData = [[NSData alloc] initWithBase64EncodedString:encoded options:NSDataBase64DecodingIgnoreUnknownCharacters];
                weakSelf.selectedAvatarView.image = avatarData ? [UIImage imageWithData:avatarData] : nil;
            } else {
                weakSelf.selectedAvatarView.image = nil;
            }
            if (peer.online) {
                const bool ok = gEngine->callPeer(peer.guid);
                weakSelf.statusLabel.text = ok ? [NSString stringWithFormat:@"Calling %@", name] : @"Call could not be started";
            } else {
                weakSelf.statusLabel.text = [NSString stringWithFormat:@"Selected offline peer %@", name];
            }
            [weakSelf refreshPeers];
        }]];
    }
    [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    if (alert.popoverPresentationController) alert.popoverPresentationController.sourceView = self.view;
    [self presentViewController:alert animated:YES completion:nil];
}

- (void)showGroupChat {
    self.selectedGuid = @"";
    self.selectedAvatarView.image = nil;
    [self refreshPeers];
}

- (void)groupCall {
    if (!gEngine) return;
    self.statusLabel.text = gEngine->callGroup() ? @"Group call started" : @"No reachable peers for group call";
}

- (void)endCall { if (gEngine) gEngine->endCall(); }

- (void)sendGroupMessage {
    if (!gEngine || self.messageField.text.length == 0) {
        self.statusLabel.text = @"Enter a message first";
        return;
    }
    gEngine->sendText(self.messageField.text.UTF8String, "");
    self.messageField.text = @"";
    [self.messageField resignFirstResponder];
    [self refreshPeers];
}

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
    {
        std::ostringstream conversation;
        const std::string thread = self.selectedGuid.length > 0 ? "dm:" + std::string(self.selectedGuid.UTF8String) : "global";
        for (const auto& message : gEngine->threadMessages(thread)) {
            conversation << (message.outgoing ? "You: " : "Peer: ") << message.text << "\n";
        }
        self.chatTextView.text = conversation.str().empty()
            ? (self.selectedGuid.length > 0 ? @"No messages in this conversation yet." : @"No group messages yet.")
            : [NSString stringWithUTF8String:conversation.str().c_str()];
    }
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
