/* leo-music-import: puts the song files of the phone into Apple's own media
 * library, with the importer of MusicLibrary.framework, so that Apple's Music
 * app shows them. Runs once at each start in the place of /usr/libexec/atc
 * (sync with a computer, which needs USB services this port does not have).
 * The library lives in the RAM overlay and is made again at every start. */
#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#include <sys/stat.h>
#include <unistd.h>

@interface ML3MusicLibrary : NSObject
+ (id)sharedLibrary;
- (void)notifyContentsDidChange;
@end
@interface MLTrackImport : NSObject
- (void)setMediaType:(unsigned)type;
- (void)setAssetFilePath:(NSString *)path;
- (void)setArtworkData:(NSData *)data;
- (void)setValue:(id)value forEntityProperty:(NSString *)property;
@end
@interface ML3TrackImporter : NSObject
- (id)initWithMusicLibrary:(ML3MusicLibrary *)library;
- (void)importTrack:(MLTrackImport *)track withCompletionBlock:(id)block;
@end
@interface ML3ComparisonPredicate : NSObject
+ (id)predicateWithProperty:(NSString *)property equalToValue:(id)value;
@end
@interface ML3Track : NSObject
+ (id)anyInLibrary:(ML3MusicLibrary *)library predicate:(id)predicate;
- (id)valueForProperty:(NSString *)property;
- (NSString *)absoluteFilePath;
@end
extern NSString *const ML3TrackPropertyTitle, *const ML3TrackPropertyArtist, *const ML3TrackPropertyAlbum, *const ML3TrackPropertyGenre,
	*const ML3TrackPropertyTotalTime, *const ML3TrackPropertyBitRate, *const ML3TrackPropertyLocationFileName, *const ML3TrackPropertyVerifiedIntegrity;

#define FOLDER @"/var/mobile/Media/iTunes_Control/Music/F00"

static void add(ML3MusicLibrary *library, NSString *path) {
	NSString *name = [path lastPathComponent], *place = [FOLDER stringByAppendingPathComponent:name];
	if ([ML3Track anyInLibrary:library predicate:[ML3ComparisonPredicate predicateWithProperty:ML3TrackPropertyLocationFileName equalToValue:name]]) {
		NSLog(@"HD2Import %@ is in the library", name);
		return;
	}
	symlink([path fileSystemRepresentation], [place fileSystemRepresentation]);
	MLTrackImport *t = [[[MLTrackImport alloc] init] autorelease];
	NSString *title = nil;
	AudioFileID file = 0;
	if (AudioFileOpenURL((CFURLRef)[NSURL fileURLWithPath:path], kAudioFileReadPermission, 0, &file) == 0) {
		CFDictionaryRef info = 0;
		UInt32 size = sizeof(info), rate = 0;
		Float64 length = 0;
		if (AudioFileGetProperty(file, kAudioFilePropertyInfoDictionary, &size, &info) == 0 && info) {
			NSDictionary *d = (NSDictionary *)info;
			title = [[[d objectForKey:@"title"] copy] autorelease];
			if ([d objectForKey:@"artist"]) [t setValue:[d objectForKey:@"artist"] forEntityProperty:ML3TrackPropertyArtist];
			if ([d objectForKey:@"album"]) [t setValue:[d objectForKey:@"album"] forEntityProperty:ML3TrackPropertyAlbum];
			if ([d objectForKey:@"genre"]) [t setValue:[d objectForKey:@"genre"] forEntityProperty:ML3TrackPropertyGenre];
			CFRelease(info);
		}
		size = sizeof(length);
		if (AudioFileGetProperty(file, kAudioFilePropertyEstimatedDuration, &size, &length) == 0)
			[t setValue:[NSNumber numberWithDouble:length * 1000] forEntityProperty:ML3TrackPropertyTotalTime];
		size = sizeof(rate);
		if (AudioFileGetProperty(file, kAudioFilePropertyBitRate, &size, &rate) == 0)
			[t setValue:[NSNumber numberWithInt:(int)(rate / 1000)] forEntityProperty:ML3TrackPropertyBitRate];
		CFDataRef art = 0;
		size = sizeof(art);
		if (AudioFileGetProperty(file, 'aart', &size, &art) == 0 && art) {       /* kAudioFilePropertyAlbumArtwork */
			[t setArtworkData:(NSData *)art];
			CFRelease(art);
		}
		AudioFileClose(file);
	}
	[t setValue:[title length] ? title : [name stringByDeletingPathExtension] forEntityProperty:ML3TrackPropertyTitle];
	[t setMediaType:1];                                                      /* a song */
	[t setAssetFilePath:place];
	ML3TrackImporter *importer = [[[ML3TrackImporter alloc] initWithMusicLibrary:library] autorelease];
	[importer importTrack:t withCompletionBlock:nil];
	ML3Track *got = [ML3Track anyInLibrary:library predicate:[ML3ComparisonPredicate predicateWithProperty:ML3TrackPropertyLocationFileName equalToValue:name]];
	NSLog(@"HD2Import %@ -> %@ title=%@ verified=%@", name, [got absoluteFilePath], [got valueForProperty:ML3TrackPropertyTitle],
	      [got valueForProperty:ML3TrackPropertyVerifiedIntegrity]);
}

int main(void) {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	sleep(10);                                                               /* let the home screen come up first */
	[[NSFileManager defaultManager] createDirectoryAtPath:FOLDER withIntermediateDirectories:YES attributes:nil error:NULL];
	ML3MusicLibrary *library = [ML3MusicLibrary sharedLibrary];
	NSLog(@"HD2Import library %@", library);
	for (NSString *folder in [NSArray arrayWithObjects:@"/Applications/Music~iphone.app", @"/var/mobile/Media/Music", nil])
		for (NSString *name in [[NSFileManager defaultManager] contentsOfDirectoryAtPath:folder error:NULL])
			if ([[NSArray arrayWithObjects:@"mp3", @"m4a", @"aac", @"wav", @"aif", @"aiff", nil] containsObject:[[name pathExtension] lowercaseString]])
				add(library, [folder stringByAppendingPathComponent:name]);
	[library notifyContentsDidChange];
	sleep(3);                                                                /* the notice is posted from a timer */
	[pool release];
	return 0;
}
