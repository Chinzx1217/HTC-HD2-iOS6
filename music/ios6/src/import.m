/* leo-music: puts the song files of the phone into Apple's own media library, with the importer of MusicLibrary.framework, so that Apple's
 * Music app shows them, and lists the ringtones. Started by /usr/lib/leo-music.dylib (extras.m) when Music opens or comes back to the front;
 * ends at once if nothing changed since the last time. A process of its own, because the library may be written under certain names only.
 *
 * Songs:     /var/mobile/Media/Music (PC tool, Wi-Fi Share, our own player) and iTunes_Control/Music. They stay where they are.
 *            Those in the folder of the Music app itself (our own player lists them too) stay there; links to them lie in iTunes_Control/Music/HD2App.
 * Ringtones: /var/mobile/Media/iTunes_Control/Ringtones/<file>.m4r
 * A song that was deleted in Music is not added again as long as its file did not change. */
#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <objc/runtime.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

@interface ML3MusicLibrary : NSObject
+ (id)sharedLibrary;
- (BOOL)requiresPostProcessing;
- (BOOL)handlePrepareDatabase;
- (BOOL)hasArtworkForCacheID:(NSString *)cacheID ensureArtworkFileExists:(BOOL)ensure;
- (BOOL)insertArtworkWithImageData:(NSData *)data forCacheID:(NSString *)cacheID;
- (void)notifyContentsDidChange;
@end
@interface MLTrackImport : NSObject
- (void)setMediaType:(unsigned)type;
- (void)setAssetFilePath:(NSString *)path;
- (void)setValue:(id)value forEntityProperty:(NSString *)property;
@end
@interface ML3TrackImporter : NSObject
- (id)initWithMusicLibrary:(ML3MusicLibrary *)library;
- (void)importTrack:(MLTrackImport *)track withCompletionBlock:(id)block;
@end
@interface ML3ComparisonPredicate : NSObject
+ (id)predicateWithProperty:(NSString *)property equalToValue:(id)value;
@end
@interface ML3AllCompoundPredicate : NSObject
+ (id)predicateMatchingPredicates:(NSArray *)predicates;
@end
@interface ML3Track : NSObject
+ (id)anyInLibrary:(ML3MusicLibrary *)library predicate:(id)predicate;
- (id)valueForProperty:(NSString *)property;
- (NSString *)absoluteFilePath;
- (BOOL)deleteFromLibrary;
@end
extern NSString *const ML3TrackPropertyTitle, *const ML3TrackPropertyArtist, *const ML3TrackPropertyAlbum, *const ML3TrackPropertyGenre,
	*const ML3TrackPropertyComposer, *const ML3TrackPropertyYear, *const ML3TrackPropertyTrackNumber, *const ML3TrackPropertyTotalTime,
	*const ML3TrackPropertyBitRate, *const ML3TrackPropertyLocationFileName, *const ML3TrackPropertyBaseLocationPath, *const ML3TrackPropertyVerifiedIntegrity, *const ML3TrackPropertyArtworkCacheID;
extern uint32_t notify_register_check(const char *, int *), notify_get_state(int, uint64_t *), notify_set_state(int, uint64_t), notify_post(const char *), notify_cancel(int);
typedef struct sqlite3 sqlite3;
extern int sqlite3_open(const char *, sqlite3 **), sqlite3_close(sqlite3 *);
extern int sqlite3_exec(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **);

#define MEDIA @"/var/mobile/Media"
#define CONTROL @"/var/mobile/Media/iTunes_Control"
#define DATABASE "/var/mobile/Media/iTunes_Control/iTunes/MediaLibrary.sqlitedb"
#define STATE @"/var/mobile/Library/Preferences/org.htcleo.music.plist"
#define BUSY "/var/mobile/Library/Preferences/.org.htcleo.music"          /* the file being read now; survives a crash of this program */
#define OFF "/var/mobile/Library/Preferences/.org.htcleo.music-off"       /* "1" = our own player is back (card_applemusic.py --back): do nothing */
#define LOCK "/var/mobile/Library/Preferences/.org.htcleo.music-lock"     /* one leo-music at a time */
enum { SONG = 8, PICTURE = 320, PICTURES_MAX = 120, DONE = 10 };          /* SONG = MLMediaType; DONE = exit status "library changed" */

/* one line on the console, which the USB serial log shows */
static void say(NSString *format, ...)
{
	va_list v;
	va_start(v, format);
	NSString *text = [[NSString alloc] initWithFormat:format arguments:v];
	va_end(v);
	dprintf(2, "%s\n", [text UTF8String]);
	[text release];
}

/* Music may drop its song when the library changes, so that waits until nothing played for three seconds. extras.m answers in Music;
 * no answer (Music is not there, or it sleeps) = nothing plays. */
static void quiet(NSString *what)
{
	int token = -1, waited = 0;
	uint64_t plays = 0;
	if (notify_register_check("org.htcleo.music.playing", &token)) return;
	for (int still = 0; still < 6; still = plays ? 0 : still + 1) {
		if (plays) sleep(3);
		if (notify_set_state(token, 0) || notify_post("org.htcleo.music.ask")) break;
		usleep(500000);
		plays = 0;
		if (notify_get_state(token, &plays)) break;
		if (plays && !waited++) say(@"leo-music: a song plays, %@ waits", what);
	}
	(void)notify_cancel(token);
	say(@"leo-music: nothing plays, now %@", what);
}

/* name -> "size time" of the audio files in a folder and in its folders */
static NSDictionary *files(NSString *top, NSArray *kinds)
{
	NSMutableDictionary *found = [NSMutableDictionary dictionary];
	NSFileManager *m = [NSFileManager defaultManager];
	for (NSString *name in [m enumeratorAtPath:top]) {
		struct stat s;
		if ([kinds containsObject:[[name pathExtension] lowercaseString]] && ![[name lastPathComponent] hasPrefix:@"."] &&
		    !stat([[top stringByAppendingPathComponent:name] fileSystemRepresentation], &s) && S_ISREG(s.st_mode))
			[found setObject:[NSString stringWithFormat:@"%lld %ld", (long long)s.st_size, (long)s.st_mtimespec.tv_sec] forKey:name];
	}
	return found;
}

/* Apple's library knows paths under Media only, so a song in the app's own folder, and its words, get a link there. The files are not touched. */
static void links(NSArray *kinds)
{
	NSFileManager *m = [NSFileManager defaultManager];
	NSString *app = @"/Applications/Music~iphone.app", *folder = CONTROL @"/Music/HD2App";
	struct stat s;
	for (NSString *name in [m contentsOfDirectoryAtPath:folder error:NULL]) {
		const char *link = [[folder stringByAppendingPathComponent:name] fileSystemRepresentation];
		if (!lstat(link, &s) && S_ISLNK(s.st_mode) && stat(link, &s)) (void)unlink(link);       /* its song is gone */
	}
	for (NSString *name in [m contentsOfDirectoryAtPath:app error:NULL]) {
		NSString *kind = [[name pathExtension] lowercaseString], *file = [app stringByAppendingPathComponent:name];
		if ([name hasPrefix:@"."] || !([kinds containsObject:kind] || [kind isEqualToString:@"lrc"])) continue;
		if (stat([file fileSystemRepresentation], &s) || !S_ISREG(s.st_mode)) continue;
		[m createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:NULL];
		const char *link = [[folder stringByAppendingPathComponent:name] fileSystemRepresentation];
		if (lstat(link, &s) && symlink([file fileSystemRepresentation], link)) say(@"leo-music: no link for a song of the app folder");
	}
}

/* tries = how often this file was begun without an end: a power cut may be the reason once, twice it is the file */
static void busy(NSString *name, int tries)
{
	static int fd = -1;
	char text[1024] = { 0 };
	if (fd < 0) fd = open(BUSY, O_RDWR | O_CREAT, 0644);
	if (name) strlcpy(text, [name fileSystemRepresentation], sizeof text - 1);
	text[sizeof text - 1] = (char)tries;
	(void)pwrite(fd, text, sizeof text, 0);
}

/* the picture of the file as a JPEG that is not larger than the screen is wide */
static NSData *picture(AudioFileID file)
{
	CFDataRef art = 0;
	UInt32 size = sizeof art;
	if (AudioFileGetProperty(file, 'aart', &size, &art) || !art) return nil;       /* kAudioFilePropertyAlbumArtwork */
	NSMutableData *out = nil;
	CGImageSourceRef source = CGImageSourceCreateWithData(art, 0);
	if (source) {
		NSDictionary *how = [NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithInt:PICTURE], (id)kCGImageSourceThumbnailMaxPixelSize,
			(id)kCFBooleanTrue, (id)kCGImageSourceCreateThumbnailFromImageAlways, nil];
		CGImageRef image = CGImageSourceCreateThumbnailAtIndex(source, 0, (CFDictionaryRef)how);
		if (image) {
			out = [NSMutableData data];
			CGImageDestinationRef to = CGImageDestinationCreateWithData((CFMutableDataRef)out, CFSTR("public.jpeg"), 1, 0);
			CGImageDestinationAddImage(to, image, 0);
			if (!CGImageDestinationFinalize(to)) out = nil;
			CFRelease(to);
			CGImageRelease(image);
		}
		CFRelease(source);
	}
	CFRelease(art);
	return [out length] ? out : nil;
}

/* the same picture has the same number, so an album has its picture once */
static long long number_of(NSData *data)
{
	unsigned long long h = 14695981039346656037ULL;
	const unsigned char *p = [data bytes];
	for (NSUInteger i = 0, n = [data length]; i < n; ++i) h = (h ^ p[i]) * 1099511628211ULL;
	return (long long)(h >> 1) | 1;
}

/* the entry of exactly this file: two folders may have a "01.mp3" */
static ML3Track *find(ML3MusicLibrary *library, NSString *path)
{
	NSString *folder = [[path stringByDeletingLastPathComponent] substringFromIndex:[MEDIA length] + 1];
	return [ML3Track anyInLibrary:library predicate:[ML3AllCompoundPredicate predicateMatchingPredicates:[NSArray arrayWithObjects:
		[ML3ComparisonPredicate predicateWithProperty:ML3TrackPropertyLocationFileName equalToValue:[path lastPathComponent]],
		[ML3ComparisonPredicate predicateWithProperty:ML3TrackPropertyBaseLocationPath equalToValue:folder], nil]]];
}

static void put(MLTrackImport *t, NSDictionary *info, NSString *key, NSString *property)
{
	NSString *v = [[info objectForKey:key] description];
	v = [v stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
	if (![v length]) return;
	if (property == ML3TrackPropertyYear || property == ML3TrackPropertyTrackNumber) {      /* "3/12" */
		if ([v intValue] > 0) [t setValue:[NSNumber numberWithInt:[v intValue]] forEntityProperty:property];
	} else [t setValue:v forEntityProperty:property];
}

static int first(void *to, int n, char **values, char **names) { (void)n; (void)names; *(int *)to = values[0] ? atoi(values[0]) : 0; return 0; }

/* one number out of the library file, 0 if it cannot be asked */
static int number(const char *question)
{
	sqlite3 *db = 0;
	int n = 0;
	if (access(DATABASE, F_OK)) return 0;
	if (!sqlite3_open(DATABASE, &db)) (void)sqlite3_exec(db, question, first, &n, 0);
	(void)sqlite3_close(db);
	return n;
}

/* A new library is an empty file, and one of another language is sorted wrongly. On an iPhone com.apple.itdbprep.server puts that right; this
 * system has no such service, so its work (tables, indexes, sorting, smart playlists) is called here. NO = cannot be used now. */
static BOOL ready(ML3MusicLibrary *library, BOOL *changed)
{
	if ([library requiresPostProcessing]) {
		BOOL good = [library handlePrepareDatabase];
		*changed = YES;
		say(@"leo-music: library prepared: %d, still to do: %d", good, [library requiresPostProcessing]);
	}
	return number("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name IN ('item','item_extra','sort_map')") == 3;
}

/* Apple's library tidies up files: preparing a new or broken library deletes every song under iTunes_Control/Music that it does not list yet
 * (removeOrphanedTracks), and taking an entry out deletes its file (_deleteAssetAtPath:). They are the only two places in MusicLibrary that delete
 * songs. Neither may run here: this program never deletes a sound file. NO = one of them is not there as known, then nothing is done at all. */
static void keep(id self, SEL s) { (void)self; (void)s; say(@"leo-music: tidying of files left out"); }
static void keep_file(id self, SEL s, id path) { (void)self; (void)s; say(@"leo-music: file kept: %@", [path lastPathComponent]); }
static BOOL files_are_safe(void)
{
	Method all = class_getInstanceMethod(objc_getClass("ML3MusicLibrary"), sel_registerName("removeOrphanedTracks"));
	Method one = class_getClassMethod(objc_getClass("ML3Track"), sel_registerName("_deleteAssetAtPath:"));
	if (!all || !one) return NO;
	(void)method_setImplementation(all, (IMP)keep);
	(void)method_setImplementation(one, (IMP)keep_file);
	return method_getImplementation(all) == (IMP)keep && method_getImplementation(one) == (IMP)keep_file;
}

/* returns the number of its picture, 0 = none; reads the tags only, never the whole file. *failed = the library did not take the song */
static long long song(ML3MusicLibrary *library, NSString *path, BOOL known, BOOL pictures, BOOL *failed)
{
	AudioFileID file = 0;
	NSDictionary *info = nil;
	MLTrackImport *t = [[[MLTrackImport alloc] init] autorelease];
	long long cover = 0;
	OSStatus bad = AudioFileOpenURL((CFURLRef)[NSURL fileURLWithPath:path], kAudioFileReadPermission, 0, &file);
	if (bad) {
		int fd = open([path fileSystemRepresentation], O_RDONLY), why = fd < 0 ? errno : 0;
		if (fd >= 0) (void)close(fd);
		say(@"leo-music: %@ is not a sound file (%d, open: %d)", [path lastPathComponent], (int)bad, why);
		if (why) *failed = YES;                                       /* it could not be opened now: tried again next time */
		return 0;
	}
	NSData *image = pictures ? picture(file) : nil;
	if (image) {
		cover = number_of(image);
		NSString *cacheID = [NSString stringWithFormat:@"%lld", cover];
		if (![library hasArtworkForCacheID:cacheID ensureArtworkFileExists:YES] && ![library insertArtworkWithImageData:image forCacheID:cacheID]) cover = 0;
	}
	if (!known) {
		UInt32 size = sizeof info, rate = 0;
		Float64 length = 0;
		if (AudioFileGetProperty(file, kAudioFilePropertyInfoDictionary, &size, &info)) info = nil;
		put(t, info, @"title", ML3TrackPropertyTitle);
		put(t, info, @"artist", ML3TrackPropertyArtist);
		put(t, info, @"album", ML3TrackPropertyAlbum);
		put(t, info, @"genre", ML3TrackPropertyGenre);
		put(t, info, @"composer", ML3TrackPropertyComposer);
		put(t, info, @"year", ML3TrackPropertyYear);
		put(t, info, @"track number", ML3TrackPropertyTrackNumber);
		if (![[[info objectForKey:@"title"] description] length])
			[t setValue:[[path lastPathComponent] stringByDeletingPathExtension] forEntityProperty:ML3TrackPropertyTitle];
		if (info) CFRelease(info);
		size = sizeof length;
		if (!AudioFileGetProperty(file, kAudioFilePropertyEstimatedDuration, &size, &length) && length > 0)
			[t setValue:[NSNumber numberWithLongLong:(long long)(length * 1000)] forEntityProperty:ML3TrackPropertyTotalTime];
		size = sizeof rate;
		if (!AudioFileGetProperty(file, kAudioFilePropertyBitRate, &size, &rate))
			[t setValue:[NSNumber numberWithInt:(int)(rate / 1000)] forEntityProperty:ML3TrackPropertyBitRate];
		if (cover) [t setValue:[NSNumber numberWithLongLong:cover] forEntityProperty:ML3TrackPropertyArtworkCacheID];
		[t setMediaType:SONG];
		[t setAssetFilePath:path];
		ML3TrackImporter *importer = [[ML3TrackImporter alloc] initWithMusicLibrary:library];
		[importer importTrack:t withCompletionBlock:nil];
		[importer release];
		ML3Track *got = find(library, path);
		*failed = !got;
		say(@"leo-music: added %@ -> %@ title=%@ picture=%lld verified=%@", [path lastPathComponent], [got absoluteFilePath],
		      [got valueForProperty:ML3TrackPropertyTitle], cover, [got valueForProperty:ML3TrackPropertyVerifiedIntegrity]);
	}
	AudioFileClose(file);
	return cover;
}

/* the list that Apple's ToneLibrary reads */
static void ringtones(NSDictionary *tones)
{
	NSString *path = CONTROL @"/iTunes/Ringtones.plist";
	NSMutableDictionary *list = [NSMutableDictionary dictionary];
	for (NSString *name in tones) {
		AudioFileID file = 0;
		Float64 length = 0;
		UInt32 size = sizeof length;
		NSString *whole = [CONTROL @"/Ringtones" stringByAppendingPathComponent:name], *title = [name stringByDeletingPathExtension];
		if (AudioFileOpenURL((CFURLRef)[NSURL fileURLWithPath:whole], kAudioFileReadPermission, 0, &file)) continue;
		(void)AudioFileGetProperty(file, kAudioFilePropertyEstimatedDuration, &size, &length);
		AudioFileClose(file);
		long long number = number_of([name dataUsingEncoding:NSUTF8StringEncoding]);
		[list setObject:[NSDictionary dictionaryWithObjectsAndKeys:title, @"Name", [NSString stringWithFormat:@"%016llX", number], @"GUID",
			[NSNumber numberWithLongLong:number], @"PID", [NSNumber numberWithInt:(int)(length * 1000)], @"Total Time", nil] forKey:name];
	}
	[[NSFileManager defaultManager] createDirectoryAtPath:CONTROL @"/iTunes" withIntermediateDirectories:YES attributes:nil error:NULL];
	[[NSDictionary dictionaryWithObject:list forKey:@"Ringtones"] writeToFile:path atomically:YES];
	CFNotificationCenterPostNotification(CFNotificationCenterGetDarwinNotifyCenter(), CFSTR("com.apple.itunesstored.RingtoneAdded"), 0, 0, 1);
	say(@"leo-music: %u ringtones", (unsigned)[list count]);
}

static int work(void)
{
	BOOL tell = NO;
	if (!files_are_safe()) { say(@"leo-music: the library is not the known one, nothing done"); return 1; }
	NSMutableDictionary *songs = [NSMutableDictionary dictionary];           /* path under Media -> size and time */
	NSArray *kinds = [NSArray arrayWithObjects:@"mp3", @"m4a", @"aac", @"wav", @"caf", @"aif", @"aiff", nil];
	links(kinds);
	for (NSString *top in [NSArray arrayWithObjects:@"Music", @"iTunes_Control/Music", nil]) {
		NSDictionary *some = files([MEDIA stringByAppendingPathComponent:top], kinds);
		for (NSString *name in some) [songs setObject:[some objectForKey:name] forKey:[top stringByAppendingPathComponent:name]];
	}
	NSDictionary *tones = files(CONTROL @"/Ringtones", [NSArray arrayWithObject:@"m4r"]);
	NSDictionary *state = [NSDictionary dictionaryWithContentsOfFile:STATE], *old = [state objectForKey:@"Songs"], *art = [state objectForKey:@"Pictures"];
	NSDictionary *had = [state objectForKey:@"Tones"];
	/* the library may be written by programs with these names only (_MLDatabaseWritabilityInfo) */
	[[NSProcessInfo processInfo] setProcessName:@"atc"];
	BOOL changed = NO;
	ML3MusicLibrary *library = [ML3MusicLibrary sharedLibrary];
	if (!library || !ready(library, &changed)) { say(@"leo-music: the library cannot be used, nothing noted"); return 1; }
	if ([old count] && !number("SELECT COUNT(*) FROM item")) old = art = nil;  /* the library is gone: everything again */
	char crashed[1024] = { 0 };
	int fd = open(BUSY, O_RDONLY);
	if (fd >= 0) { (void)read(fd, crashed, sizeof crashed); close(fd); }
	int tries = crashed[sizeof crashed - 1];
	crashed[sizeof crashed - 1] = 0;
	NSString *bad = crashed[0] ? [NSString stringWithUTF8String:crashed] : nil;

	BOOL tones_new = ![tones isEqualToDictionary:had ? had : [NSDictionary dictionary]], songs_new = ![songs isEqualToDictionary:old ? old : [NSDictionary dictionary]];
	BOOL covers = [art count] && access("/var/mobile/Media/iTunes_Control/iTunes/Artwork", F_OK);
	if (!tones_new && !songs_new && !covers && !bad) return changed ? DONE : 0;
	say(@"leo-music: %u songs (%u known), %u ringtones, pictures again=%d", (unsigned)[songs count], (unsigned)[old count], (unsigned)[tones count], covers);
	if (tones_new) ringtones(tones);

	NSMutableDictionary *done = [NSMutableDictionary dictionary], *now = [NSMutableDictionary dictionary];
	if (songs_new || covers || bad) {
		NSMutableSet *numbers = [NSMutableSet set];
		for (NSString *name in [[songs allKeys] sortedArrayUsingSelector:@selector(compare:)]) {
			NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
			NSString *stamp = [songs objectForKey:name];
			NSNumber *before = [art objectForKey:name];
			BOOL same = [stamp isEqual:[old objectForKey:name]], failed = NO;
			@try {
				BOOL again = [name isEqualToString:bad];
				if (again && tries > 1) {                                 /* noted at once, another file may stop this program too */
					say(@"leo-music: %@ stopped this program twice, left out", name);
					NSMutableDictionary *noted = [NSMutableDictionary dictionaryWithDictionary:old];
					[noted setObject:stamp forKey:name];
					[[NSDictionary dictionaryWithObjectsAndKeys:noted, @"Songs", art ? art : [NSDictionary dictionary], @"Pictures", tones, @"Tones", nil]
						writeToFile:STATE atomically:YES];
				}
				else if (same && (!covers || !before)) { if (before) [now setObject:before forKey:name]; }
				else {
					busy(name, again ? tries + 1 : 1);
					NSString *path = [MEDIA stringByAppendingPathComponent:name];
					ML3Track *entry = find(library, path);
					if (entry && !same && [old objectForKey:name]) {          /* another song under the old name: its old entry goes */
						[entry deleteFromLibrary];
						entry = nil;
					}
					long long n = song(library, path, entry != nil, [numbers count] < PICTURES_MAX, &failed);
					changed |= !failed;
					busy(nil, 0);
					if (n) { [now setObject:[NSNumber numberWithLongLong:n] forKey:name]; [numbers addObject:[NSNumber numberWithLongLong:n]]; }
				}
			} @catch (NSException *e) { say(@"leo-music: %@: %@", name, e); busy(nil, 0); failed = YES; }
			if (!failed) [done setObject:stamp forKey:name];                  /* a song that failed is tried again next time */
			[pool release];
		}
		for (NSString *name in old)                                       /* files that are not there any more */
			if (![songs objectForKey:name]) { [find(library, [MEDIA stringByAppendingPathComponent:name]) deleteFromLibrary]; changed = YES; }
		tell = changed;
	}
	else { [done setDictionary:songs]; if (art) [now setDictionary:art]; }
	[[NSDictionary dictionaryWithObjectsAndKeys:done, @"Songs", now, @"Pictures", tones, @"Tones", nil] writeToFile:STATE atomically:YES];
	busy(nil, 0);
	unsigned lost = 0;
	for (NSString *name in songs) {
		struct stat s;
		if (lstat([[MEDIA stringByAppendingPathComponent:name] fileSystemRepresentation], &s)) { ++lost; say(@"leo-music: FILE GONE: %@", name); }
	}
	say(@"leo-music: %u song files, %u gone", (unsigned)[songs count], lost);
	if (tell) {
		quiet(@"the notice of new songs");
		[library notifyContentsDidChange];
		CFRunLoopRunInMode(kCFRunLoopDefaultMode, 3, false);                  /* the notice is posted from a timer */
		say(@"leo-music: notice of new songs sent");
	}
	return DONE;
}

int main(int argc, char **argv)
{
	extern char **environ;
	if (argc > 1) {
		NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
		int result = work();
		[pool release];
		_exit(result);
	}
	char off = 0;
	int mark = open(OFF, O_RDONLY);
	if (mark >= 0) { (void)read(mark, &off, 1); (void)close(mark); }
	if (off == '1') return 0;
	int console = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (console >= 0) { (void)dup2(console, 2); (void)close(console); }
	if (getuid() == 0 && (setgid(501) || setuid(501))) return 0;             /* mobile, like the Music app: both write the library */
	(void)setpriority(PRIO_PROCESS, 0, 15);
	/* Boot, Settings and Music all start this program. The lock goes on to the process started below and ends with the last of the two, also after a crash. */
	int only = open(LOCK, O_RDWR | O_CREAT, 0644);
	if (only < 0 || flock(only, LOCK_EX | LOCK_NB)) { dprintf(2, "leo-music: another one is at work, or no lock; nothing done\n"); return 0; }
	char *arguments[] = { argv[0], (char *)"work", 0 };
	int pid = 0, status = 0;
	if (posix_spawn(&pid, argv[0], 0, 0, arguments, environ) || waitpid(pid, &status, 0) != pid) return 1;
	if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return 0;
	if (!WIFEXITED(status) || WEXITSTATUS(status) != DONE) return 1;         /* the next opening of Music tries again */
	/* The other process is gone. Closed as the last user, SQLite moves the write-ahead log into the library file,
	 * so that a power cut finds one small complete file. */
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	quiet(@"the tidying");
	[pool release];
	sqlite3 *db = 0;
	if (!sqlite3_open(DATABASE, &db)) (void)sqlite3_exec(db, "PRAGMA wal_checkpoint(RESTART)", 0, 0, 0);
	(void)sqlite3_close(db);
	return 0;
}
