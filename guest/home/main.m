// SPDX-License-Identifier: GPL-3.0-or-later
// The icon on iOS's Home Screen that goes back to Android's: it asks iDroid to
// (AndroidHome.java, by GuestShare), then leaves iOS on its Home Screen, where it is found
// the next time.
#import <UIKit/UIKit.h>

@interface UIApplication (Suspend)
- (void)suspend;
@end

static NSString *const shareDir = @"/private/var/mobile/Media/iDroidShare";

static BOOL ask(void) {
  NSFileManager *files = NSFileManager.defaultManager;
  [files createDirectoryAtPath:shareDir withIntermediateDirectories:YES attributes:nil error:nil];
  // iDroid watches the folder for files moved to it.
  NSString *name = [@"home-" stringByAppendingString:NSUUID.UUID.UUIDString.lowercaseString];
  NSString *part = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
  NSString *made = [shareDir stringByAppendingPathComponent:name];
  if (![NSData.data writeToFile:part atomically:NO]) return NO;
  if ([files moveItemAtPath:part toPath:made error:nil]) return YES;
  [files removeItemAtPath:part error:nil];
  return NO;
}

@interface HomeDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation HomeDelegate
@end

@interface HomeScene : UIResponder <UIWindowSceneDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation HomeScene {
  UILabel *failed;
}
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
  self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
  UIViewController *root = [UIViewController new];
  root.view.backgroundColor = UIColor.systemBackgroundColor;
  failed = [[UILabel alloc] initWithFrame:root.view.bounds];
  failed.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
  failed.textAlignment = NSTextAlignmentCenter;
  failed.numberOfLines = 0;
  failed.hidden = YES;
  failed.text = [NSLocale.preferredLanguages.firstObject hasPrefix:@"zh"]
      ? @"无法返回安卓，请用安卓的回桌面手势" : @"Could not go back. Use Android's Home gesture.";
  [root.view addSubview:failed];
  self.window.rootViewController = root;
  [self.window makeKeyAndVisible];
}
- (void)sceneDidBecomeActive:(UIScene *)scene {
  if (!(failed.hidden = ask())) return;
  // Android's Home Screen is over this by then.
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 2), dispatch_get_main_queue(), ^{
    UIApplication *app = UIApplication.sharedApplication;
    if ([app respondsToSelector:@selector(suspend)]) [app suspend];
  });
}
- (void)sceneDidDisconnect:(UIScene *)scene { self.window = nil; }
@end

int main(int argc, char **argv) {
  @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(HomeDelegate.class)); }
}
