/*
 * Copyright 2013, winocm. <winocm@icloud.com>
 * All rights reserved.
 * 
 * Redistribution and use in source and binary forms, with or without modification,
 * are permitted provided that the following conditions are met:
 * 
 *   Redistributions of source code must retain the above copyright notice, this
 *   list of conditions and the following disclaimer.
 * 
 *   Redistributions in binary form must reproduce the above copyright notice, this
 *   list of conditions and the following disclaimer in the documentation and/or
 *   other materials provided with the distribution.
 * 
 *   If you are going to use this software in any form that does not involve
 *   releasing the source to this project or improving it, let me know beforehand.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
 * ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
/*
 * PE boot-args support.
 */

#include <mach/mach_types.h>
#include <pexpert/pexpert.h>
#include <pexpert/arm/boot.h>

/**
 * PE_boot_args
 *
 * Return boot-args the system was booted with.
 */
#if defined(BOARD_CONFIG_QSD8250_LEO)
/* HD2: MAGLDR does not hand startup.txt's cmdline to the kernel on the phone.
 * Text after the marker (NUL terminated) is appended to the command line that
 * did arrive; work/tools/kargs.py writes it into the finished zImage (the
 * kernel is stored uncompressed there). Empty slot = unchanged command line.
 * Not const and not static: the compiler must read it at run time. */
char leo_extra_boot_args[128] = "LEOXARGS>";
static char leo_merged_boot_args[BOOT_LINE_LENGTH + 128];
static int leo_boot_args_merged;
char *PE_boot_args(void)
{
    char *line = ((boot_args *) PE_state.bootArgs)->CommandLine;
    volatile char *extra = leo_extra_boot_args + 9;
    unsigned int n = 0, i;
    if (!*extra)
        return line;
    if (leo_boot_args_merged)
        return leo_merged_boot_args;
    for (i = 0; i < BOOT_LINE_LENGTH - 1 && line[i]; i++)
        leo_merged_boot_args[n++] = line[i];
    leo_merged_boot_args[n++] = ' ';
    for (i = 0; i < 118 && extra[i]; i++)
        leo_merged_boot_args[n++] = extra[i];
    leo_merged_boot_args[n] = 0;
    leo_boot_args_merged = 1;
    return leo_merged_boot_args;
}
#else
char *PE_boot_args(void)
{
    return ((boot_args *) PE_state.bootArgs)->CommandLine;
}
#endif
