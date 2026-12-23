#ifndef IOS6_LEO_PLAIN_KEY_STATE_H
#define IOS6_LEO_PLAIN_KEY_STATE_H
#include <stdint.h>
#if KERNEL
#include <sys/types.h>
#else
#include <stddef.h>
#endif

#define IOS6LEO_PLAIN_MARKER_PATH "/System/Library/HD2Port/PlaintextNoPasscode-v1"
#define IOS6LEO_PLAIN_MARKER_CONTENT \
 "HD2Port PlaintextNoPasscode v1\n" \
 "Fresh fixture; no configured passcode or keybags.\n" \
 "No Apple encryption or authentication is implemented.\n"

/* These are policy results, not Apple authentication or keybag status codes. */
enum IOS6LeoPlainKeyResult {
 IOS6LeoPlainOK, IOS6LeoPlainBadArgument, IOS6LeoPlainNotReady,
 IOS6LeoPlainUnsupported
};
struct IOS6LeoPlainKeyCall {
 uint32_t scalarInputCount, scalarOutputCount;
 size_t structureInputSize, structureOutputSize;
 int hasInputDescriptor, hasOutputDescriptor;
 uint64_t *scalarOutput;
};
typedef int (*IOS6LeoPlainProvisionCheck)(void *);

int ios6leo_plain_marker_valid(const void *, size_t, unsigned, unsigned,
                              unsigned, unsigned);
int ios6leo_plain_directory_empty(const void *, size_t, int, int);
int ios6leo_plain_dispatch(unsigned, const IOS6LeoPlainKeyCall *, int *,
                          IOS6LeoPlainProvisionCheck, void *);

/* Attach to IOResources under the compatibility path used by stock MKB.
 * The class/registry metadata explicitly describe a software-only backend.
 */
extern "C" int ios6leo_publish_plain_key_state(void);
#endif
