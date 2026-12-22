#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>

#include "engine.h"
#include "util.h"

#include <memory>
#include <sstream>

static std::unique_ptr<vc::Engine> gEngine;

@interface VCViewController : UIViewController <UITextFieldDelegate, NSURLSessionTaskDelegate>
@property(nonatomic,strong) UILabel *statusLabel;
@property(nonatomic,strong) UILabel *titleLabel;
@property(nonatomic,strong) UITextView *peerTextView;
@property(nonatomic,strong) UITextView *chatTextView;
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

    UIScrollView *scrollView = [[UIScrollView alloc] init];
    scrollView.translatesAutoresizingMaskIntoConstraints = NO;
    scrollView.alwaysBounceVertical = YES;
    [self.view addSubview:scrollView];
    [NSLayoutConstraint activateConstraints:@[
        [scrollView.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor],
        [scrollView.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor],
        [scrollView.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor],
        [scrollView.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor]
    ]];

    UIStackView *stack = [[UIStackView alloc] init];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 12;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [scrollView addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[
        [stack.leadingAnchor constraintEqualToAnchor:scrollView.contentLayoutGuide.leadingAnchor constant:18],
        [stack.trailingAnchor constraintEqualToAnchor:scrollView.contentLayoutGuide.trailingAnchor constant:-18],
        [stack.topAnchor constraintEqualToAnchor:scrollView.contentLayoutGuide.topAnchor constant:18],
        [stack.bottomAnchor constraintEqualToAnchor:scrollView.contentLayoutGuide.bottomAnchor constant:-18],
        [stack.widthAnchor constraintEqualToAnchor:scrollView.frameLayoutGuide.widthAnchor constant:-36]
    ]];

    UILabel *title = [[UILabel alloc] init];
    title.text = @"🪐 VoiceConnect P2P";
    self.titleLabel = title;
    title.textColor = UIColor.whiteColor;
    title.font = [UIFont systemFontOfSize:27 weight:UIFontWeightBold];
    [stack addArrangedSubview:title];
    [stack addArrangedSubview:[self button:@"Choose avatar" action:@selector(chooseAvatar)]];

    self.statusLabel = [[UILabel alloc] init];
    self.statusLabel.text = @"Starting native C++ engine…";
    self.statusLabel.textColor = [UIColor colorWithWhite:0.75 alpha:1];
    self.statusLabel.numberOfLines = 0;
    [stack addArrangedSubview:self.statusLabel];

    UIStackView *actions = [[UIStackView alloc] init];
    actions.axis = UILayoutConstraintAxisVertical;
    actions.spacing = 8;
    actions.alignment = UIStackViewAlignmentFill;
    [actions addArrangedSubview:[self button:@"Discover LAN peers" action:@selector(discoverPeers)]];
    [actions addArrangedSubview:[self button:@"Room directory" action:@selector(roomDirectoryPrompt)]];
    [actions addArrangedSubview:[self button:@"Internet peers" action:@selector(peerDirectoryPrompt)]];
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

    self.messageField = [[UITextField alloc] init];
    self.messageField.placeholder = @"Message selected peer";
    self.messageField.borderStyle = UITextBorderStyleRoundedRect;
    self.messageField.backgroundColor = UIColor.whiteColor;
    self.messageField.delegate = self;
    [stack addArrangedSubview:self.messageField];
    [stack addArrangedSubview:[self button:@"Send message" action:@selector(sendMessage)]];
    [stack addArrangedSubview:[self button:@"Send to group / room" action:@selector(sendGroupMessage)]];

    UILabel *chatHeading = [[UILabel alloc] init];
    chatHeading.text = @"CHAT · group or selected peer";
    chatHeading.textColor = [UIColor colorWithRed:0.40 green:0.76 blue:1 alpha:1];
    chatHeading.font = [UIFont systemFontOfSize:12 weight:UIFontWeightBold];
    [stack addArrangedSubview:chatHeading];

    self.chatTextView = [[UITextView alloc] init];
    self.chatTextView.editable = NO;
    self.chatTextView.backgroundColor = [UIColor colorWithWhite:1 alpha:0.06];
    self.chatTextView.textColor = UIColor.whiteColor;
    self.chatTextView.font = [UIFont systemFontOfSize:13];
    self.chatTextView.text = @"No group messages yet.";
    self.chatTextView.layer.cornerRadius = 10;
    [self.chatTextView.heightAnchor constraintGreaterThanOrEqualToConstant:120].active = YES;
    [stack addArrangedSubview:self.chatTextView];

    AVAudioSession *session = AVAudioSession.sharedInstance;
    [session requestRecordPermission:^(BOOL granted) {
        dispatch_async(dispatch_get_main_queue(), ^{ [self startEngine]; });
    }];
}

- (void)chooseAvatar {
    NSArray<NSString *> *avatars = @[@"🪐 Orbit", @"☄️ Comet", @"🌊 Wave", @"✨ Spark", @"🦊 Fox", @"🦉 Owl", @"🐈 Cat", @"🐕 Dog", @"🍃 Leaf", @"🌸 Flower", @"🏔️ Mountain", @"🤖 Robot", @"🛰️ Satellite", @"🌙 Moon", @"☀️ Sun", @"💜 Heart"];
    UIAlertController *picker = [UIAlertController alertControllerWithTitle:@"Choose your avatar" message:nil preferredStyle:UIAlertControllerStyleActionSheet];
    __weak VCViewController *weakSelf = self;
    for (NSString *avatar in avatars) {
        [picker addAction:[UIAlertAction actionWithTitle:avatar style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            weakSelf.titleLabel.text = [NSString stringWithFormat:@"%@ VoiceConnect P2P", [avatar componentsSeparatedByString:@" "].firstObject];
            weakSelf.statusLabel.text = [NSString stringWithFormat:@"Avatar selected: %@", avatar];
        }]];
    }
    [picker addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    if (picker.popoverPresentationController) picker.popoverPresentationController.sourceView = self.view;
    [self presentViewController:picker animated:YES completion:nil];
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



- (void)peerDirectoryPrompt {
    UIAlertController *prompt = [UIAlertController alertControllerWithTitle:@"Authenticated internet peer discovery"
        message:@"Enter the HTTPS peer-directory URL and bearer token. The token is not saved."
        preferredStyle:UIAlertControllerStyleAlert];
    [prompt addTextFieldWithConfigurationHandler:^(UITextField *field) {
        field.placeholder = @"https://host/v1/discovery/peers";
        field.keyboardType = UIKeyboardTypeURL;
        field.autocapitalizationType = UITextAutocapitalizationTypeNone;
    }];
    [prompt addTextFieldWithConfigurationHandler:^(UITextField *field) {
        field.placeholder = @"Bearer token";
        field.secureTextEntry = YES;
        field.autocapitalizationType = UITextAutocapitalizationTypeNone;
    }];
    __weak VCViewController *weakSelf = self;
    [prompt addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [prompt addAction:[UIAlertAction actionWithTitle:@"Discover" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        NSString *urlText = prompt.textFields.firstObject.text ?: @"";
        NSString *token = prompt.textFields.count > 1 ? (prompt.textFields[1].text ?: @"") : @"";
        [weakSelf fetchPeerDirectory:urlText token:token];
    }]];
    [self presentViewController:prompt animated:YES completion:nil];
}

- (void)fetchPeerDirectory:(NSString *)urlText token:(NSString *)token {
    NSURL *url = [NSURL URLWithString:urlText];
    if (![url.scheme.lowercaseString isEqualToString:@"https"] ||
        url.host.length == 0 || url.user.length > 0 || token.length < 32) {
        self.statusLabel.text = @"Use a valid HTTPS peer directory URL and bearer token.";
        return;
    }
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url
        cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:8.0];
    request.HTTPMethod = @"GET";
    [request setValue:[@"Bearer " stringByAppendingString:token] forHTTPHeaderField:@"Authorization"];
    [request setValue:@"application/json" forHTTPHeaderField:@"Accept"];
    [request setValue:@"no-store" forHTTPHeaderField:@"Cache-Control"];
    self.statusLabel.text = @"Fetching authenticated internet peers…";
    NSURLSessionConfiguration *configuration = [NSURLSessionConfiguration ephemeralSessionConfiguration];
    configuration.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
    configuration.URLCache = nil;
    NSURLSession *session = [NSURLSession sessionWithConfiguration:configuration delegate:self delegateQueue:NSOperationQueue.mainQueue];
    __weak VCViewController *weakSelf = self;
    NSURLSessionDataTask *task = [session dataTaskWithRequest:request completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
        VCViewController *strongSelf = weakSelf;
        if (!strongSelf) return;
        if (error || ![response isKindOfClass:NSHTTPURLResponse.class] ||
            ((NSHTTPURLResponse *)response).statusCode != 200 || data.length > 1024 * 1024) {
            strongSelf.statusLabel.text = error.localizedDescription ?: @"Peer directory request failed or exceeded response limits.";
            [session finishTasksAndInvalidate];
            return;
        }
        NSString *body = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
        if (!body || !gEngine) {
            strongSelf.statusLabel.text = @"Peer directory returned invalid UTF-8 or engine is unavailable.";
            [session finishTasksAndInvalidate];
            return;
        }
        std::string parseError;
        const bool ok = gEngine->store().mergePeerDirectory(body.UTF8String, &parseError);
        strongSelf.statusLabel.text = ok ? @"Internet peer directory updated; peers remain pending approval." :
            [NSString stringWithFormat:@"Peer directory response rejected: %s", parseError.c_str()];
        [strongSelf refreshPeers];
        [session finishTasksAndInvalidate];
    }];
    [task resume];
}

- (void)roomDirectoryPrompt {
    UIAlertController *prompt = [UIAlertController alertControllerWithTitle:@"Authenticated room discovery"
        message:@"Enter an HTTPS room-directory URL and bearer token. The token is not saved."
        preferredStyle:UIAlertControllerStyleAlert];
    [prompt addTextFieldWithConfigurationHandler:^(UITextField *field) {
        field.placeholder = @"https://host/v1/discovery/rooms";
        field.keyboardType = UIKeyboardTypeURL;
        field.autocapitalizationType = UITextAutocapitalizationTypeNone;
    }];
    [prompt addTextFieldWithConfigurationHandler:^(UITextField *field) {
        field.placeholder = @"Bearer token";
        field.secureTextEntry = YES;
        field.autocapitalizationType = UITextAutocapitalizationTypeNone;
    }];
    __weak VCViewController *weakSelf = self;
    [prompt addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [prompt addAction:[UIAlertAction actionWithTitle:@"Fetch" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        NSString *urlText = prompt.textFields.firstObject.text ?: @"";
        NSString *token = prompt.textFields.count > 1 ? (prompt.textFields[1].text ?: @"") : @"";
        [weakSelf fetchRoomDirectory:urlText token:token];
    }]];
    [self presentViewController:prompt animated:YES completion:nil];
}

- (void)fetchRoomDirectory:(NSString *)urlText token:(NSString *)token {
    NSURL *url = [NSURL URLWithString:urlText];
    if (![url.scheme.lowercaseString isEqualToString:@"https"] ||
        url.host.length == 0 || url.user.length > 0 || token.length < 32) {
        self.statusLabel.text = @"Use a valid HTTPS URL and bearer token.";
        return;
    }
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url
        cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:8.0];
    request.HTTPMethod = @"GET";
    [request setValue:[@"Bearer " stringByAppendingString:token] forHTTPHeaderField:@"Authorization"];
    [request setValue:@"application/json" forHTTPHeaderField:@"Accept"];
    [request setValue:@"no-store" forHTTPHeaderField:@"Cache-Control"];
    self.statusLabel.text = @"Fetching authenticated room directory…";
    NSURLSessionConfiguration *configuration = [NSURLSessionConfiguration ephemeralSessionConfiguration];
    configuration.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
    configuration.URLCache = nil;
    NSURLSession *session = [NSURLSession sessionWithConfiguration:configuration delegate:self delegateQueue:NSOperationQueue.mainQueue];
    __weak VCViewController *weakSelf = self;
    NSURLSessionDataTask *task = [session dataTaskWithRequest:request completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
        VCViewController *strongSelf = weakSelf;
        if (!strongSelf) return;
        if (error || ![response isKindOfClass:NSHTTPURLResponse.class] ||
            ((NSHTTPURLResponse *)response).statusCode != 200 || data.length > 1024 * 1024) {
            strongSelf.statusLabel.text = error.localizedDescription ?: @"Room directory request failed or exceeded response limits.";
            [session finishTasksAndInvalidate];
            return;
        }
        NSString *body = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
        if (!body || !gEngine) {
            strongSelf.statusLabel.text = @"Room directory returned invalid UTF-8 or engine is unavailable.";
            [session finishTasksAndInvalidate];
            return;
        }
        std::string parseError;
        const bool ok = gEngine->store().mergeRoomDirectory(body.UTF8String, &parseError);
        strongSelf.statusLabel.text = ok ? @"Room directory updated and saved." :
            [NSString stringWithFormat:@"Directory response rejected: %s", parseError.c_str()];
        [strongSelf refreshPeers];
        [session finishTasksAndInvalidate];
    }];
    [task resume];
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task
 willPerformHTTPRedirection:(NSHTTPURLResponse *)response
        newRequest:(NSURLRequest *)request
 completionHandler:(void (^)(NSURLRequest * _Nullable))completionHandler {
    completionHandler(nil);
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
        const bool peerOnline = peer.online;
        NSString *guid = [NSString stringWithUTF8String:peerGuid.c_str()];
        NSString *name = [NSString stringWithUTF8String:peer.nickname.c_str()];
        NSString *label = [NSString stringWithFormat:@"%@%@", peerOnline ? @"● " : @"○ ", name.length ? name : guid];
        [alert addAction:[UIAlertAction actionWithTitle:label style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            weakSelf.selectedGuid = guid;
            if (peerOnline) {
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

- (void)showGroupChat {
    self.selectedGuid = @"";
    [self refreshPeers];
}

- (void)groupCall {
    if (!gEngine) return;
    self.statusLabel.text = gEngine->callGroup() ? @"Group call started" : @"No reachable peers for group call";
}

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
    const auto discoveryCache = gEngine->store().discoveryCacheSnapshot();
    const auto& rooms = discoveryCache.rooms;
    self.statusLabel.text = [NSString stringWithFormat:@"%s · %d online / %d known · %zu rooms · %s",
        stats.conn_state.c_str(), stats.peers_online, stats.peers_known, rooms.size(), stats.local_ip.c_str()];
    std::ostringstream text;
    for (const auto& peer : peers) {
        text << (peer.online ? "● " : "○ ") << peer.nickname << "\n"
             << peer.ip << " · " << peer.guid << "\n\n";
    }
    if (peers.empty()) text << "No peers discovered yet. Tap Discover to search your LAN/bootstrap peers.\n";
    text << "\nROOM DIRECTORY\n";
    for (const auto& room : rooms) text << room.room_id << " · " << room.peer_count << " peers\n";
    if (rooms.empty()) text << "No directory rooms cached.\n";
    text << "\nINTERNET PEERS (PENDING APPROVAL)\n";
    for (const auto& peer : discoveryCache.peers) {
        if (peer.source != "authenticated-rendezvous") continue;
        text << peer.display_name << " · " << peer.peer_id << " · Pending; identity not verified\n";
    }
    self.peerTextView.text = [NSString stringWithUTF8String:text.str().c_str()];

    std::ostringstream conversation;
    const std::string thread = self.selectedGuid.length > 0
        ? "dm:" + std::string(self.selectedGuid.UTF8String)
        : "global";
    for (const auto& message : gEngine->threadMessages(thread)) {
        conversation << (message.outgoing ? "You: " : "Peer: ") << message.text << "\n";
    }
    self.chatTextView.text = conversation.str().empty()
        ? (self.selectedGuid.length > 0 ? @"No messages in this conversation yet." : @"No group messages yet.")
        : [NSString stringWithUTF8String:conversation.str().c_str()];
}

- (BOOL)textFieldShouldReturn:(UITextField *)textField {
    if (self.selectedGuid.length > 0) [self sendMessage];
    else [self sendGroupMessage];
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
