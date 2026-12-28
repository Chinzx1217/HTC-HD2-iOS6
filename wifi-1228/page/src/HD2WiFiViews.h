#import "Preferences.h"

/* Specifier property keys of a network row */
#define HD2KeyNetwork  @"hd2Network"   /* NSNumber: index into the controller's table */
#define HD2KeySecure   @"hd2Secure"    /* NSNumber BOOL */
#define HD2KeyBars     @"hd2Bars"      /* NSNumber 0..3, -1 = not heard */
#define HD2KeyMark     @"hd2Mark"      /* NSNumber: HD2MarkNone / Joining / Joined */
#define HD2KeyOther    @"hd2Other"     /* on the "Other..." row */
#define HD2KeyHeader   @"hd2Header"    /* on the "Choose a Network..." group */
enum { HD2MarkNone = 0, HD2MarkJoining = 1, HD2MarkJoined = 2 };

#define HD2HeaderSpinnerTag 0x48443257

/* Apple's own iOS 6 Wi-Fi artwork, loaded from the AirPortSettings bundle
 * that is still on the root filesystem (nil if a file is missing). */
UIImage *HD2WiFiImage(NSString *name);

/* Apple's own words in the language of the phone, read out of the same bundle when needed. table: "AirPort", "Networks",
 * "Other Network", "Settings". The last argument is shown if Apple's file does not have the key. */
NSString *HD2WiFiText(NSString *table, NSString *key, NSString *otherwise);
/* The few sentences Apple does not have, in the same language. */
enum { HD2OwnUnsupported, HD2OwnNotForgotten, HD2OwnSavedNetworks, HD2OwnNotInRange, HD2OwnNoSaved, HD2OwnNotFound, HD2OwnNotFoundWhy, HD2OwnTryAnyway };
NSString *HD2WiFiOwnText(int which);

/* A network row: check mark / spinner on the left, lock + signal on the right. */
@interface HD2WiFiNetworkCell : PSTableCell
@end

/* "Choose a Network..." group header with the scanning spinner. */
UIView *HD2WiFiNetworksHeader(NSString *title, float width);
float HD2WiFiNetworksHeaderHeight(void);
