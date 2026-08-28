#import "UpdaterBridge.h"

#include "updater/updater.h"

@implementation UpdaterBridge {
  Updater* _updater;
}

- (instancetype)initWithBaseDir:(NSString*)baseDir
                       patchDir:(NSString*)patchDir
                            cdn:(NSString*)cdn
                      publicKey:(NSString*)publicKey
                       platform:(NSString*)platform {
  self = [super init];
  if (self) {
    UpdaterConfig cfg{};
    cfg.base_dir = baseDir.length ? baseDir.UTF8String : nullptr;
    cfg.patch_dir = patchDir.UTF8String;
    cfg.cdn_base = cdn.UTF8String;
    cfg.public_key_hex = publicKey.length ? publicKey.UTF8String : nullptr;
    cfg.platform = platform.UTF8String;
    _updater = updater_create(&cfg);
  }
  return self;
}

- (BOOL)run:(NSError**)error {
  int rc = updater_run(_updater, nullptr, nullptr);
  if (rc != 0) {
    if (error) {
      *error = [NSError errorWithDomain:@"simple-updater"
                                   code:rc
                               userInfo:@{NSLocalizedDescriptionKey : @(updater_last_error(_updater))}];
    }
    return NO;
  }
  return YES;
}

- (NSArray<NSString*>*)mountList {
  const char** paths = nullptr;
  int count = 0;
  updater_mount_list(_updater, &paths, &count);
  NSMutableArray<NSString*>* out = [NSMutableArray arrayWithCapacity:(NSUInteger)count];
  for (int i = 0; i < count; ++i) {
    [out addObject:@(paths[i])];
  }
  return out;
}

- (BOOL)needsRestart {
  return updater_needs_restart(_updater) != 0;
}

- (void)dealloc {
  updater_destroy(_updater);
}

@end
