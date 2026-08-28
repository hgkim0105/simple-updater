#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface UpdaterBridge : NSObject
- (instancetype)initWithBaseDir:(nullable NSString*)baseDir
                       patchDir:(NSString*)patchDir
                            cdn:(NSString*)cdn
                      publicKey:(nullable NSString*)publicKey
                       platform:(NSString*)platform;
- (BOOL)run:(NSError* _Nullable* _Nullable)error;
- (NSArray<NSString*>*)mountList;
- (BOOL)needsRestart;
@end

NS_ASSUME_NONNULL_END
