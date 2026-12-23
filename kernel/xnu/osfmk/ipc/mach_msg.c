/* HTC HD2 integration/publication changes: Garysss123, 2026-10-04. Original license notices are preserved. */
/*
 * Copyright (c) 2000-2007 Apple Inc. All rights reserved.
 *
 * @APPLE_OSREFERENCE_LICENSE_HEADER_START@
 * 
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. The rights granted to you under the License
 * may not be used to create, or enable the creation or redistribution of,
 * unlawful or unlicensed copies of an Apple operating system, or to
 * circumvent, violate, or enable the circumvention or violation of, any
 * terms of an Apple operating system software license agreement.
 * 
 * Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this file.
 * 
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 * 
 * @APPLE_OSREFERENCE_LICENSE_HEADER_END@
 */
/*
 * @OSF_COPYRIGHT@
 */
/* 
 * Mach Operating System
 * Copyright (c) 1991,1990,1989 Carnegie Mellon University
 * All Rights Reserved.
 * 
 * Permission to use, copy, modify and distribute this software and its
 * documentation is hereby granted, provided that both the copyright
 * notice and this permission notice appear in all copies of the
 * software, derivative works or modified versions, and any portions
 * thereof, and that both notices appear in supporting documentation.
 * 
 * CARNEGIE MELLON ALLOWS FREE USE OF THIS SOFTWARE IN ITS "AS IS"
 * CONDITION.  CARNEGIE MELLON DISCLAIMS ANY LIABILITY OF ANY KIND FOR
 * ANY DAMAGES WHATSOEVER RESULTING FROM THE USE OF THIS SOFTWARE.
 * 
 * Carnegie Mellon requests users of this software to return to
 * 
 *  Software Distribution Coordinator  or  Software.Distribution@CS.CMU.EDU
 *  School of Computer Science
 *  Carnegie Mellon University
 *  Pittsburgh PA 15213-3890
 * 
 * any improvements or extensions that they make and grant Carnegie Mellon
 * the rights to redistribute these changes.
 */
/*
 * NOTICE: This file was modified by McAfee Research in 2004 to introduce
 * support for mandatory and extensible security protections.  This notice
 * is included in support of clause 2.2 (b) of the Apple Public License,
 * Version 2.0.
 * Copyright (c) 2005 SPARTA, Inc.
 */
/*
 */
/*
 *	File:	ipc/mach_msg.c
 *	Author:	Rich Draves
 *	Date:	1989
 *
 *	Exported message traps.  See mach/message.h.
 */

#include <mach/mach_types.h>
#include <mach/kern_return.h>
#include <mach/port.h>
#include <mach/message.h>
#include <mach/mig_errors.h>
#include <mach/mach_traps.h>

#include <kern/kern_types.h>
#include <kern/assert.h>
#include <kern/counters.h>
#include <kern/cpu_number.h>
#include <kern/ipc_kobject.h>
#include <kern/ipc_mig.h>
#include <kern/task.h>
#include <kern/thread.h>
#include <kern/lock.h>
#include <kern/sched_prim.h>
#include <kern/exception.h>
#include <kern/misc_protos.h>
#include <kern/kalloc.h>
#include <kern/processor.h>
#include <kern/syscall_subr.h>

#include <vm/vm_map.h>

#include <ipc/ipc_types.h>
#include <ipc/ipc_kmsg.h>
#include <ipc/ipc_mqueue.h>
#include <ipc/ipc_object.h>
#include <ipc/ipc_notify.h>
#include <ipc/ipc_port.h>
#include <ipc/ipc_pset.h>
#include <ipc/ipc_space.h>
#include <ipc/ipc_entry.h>

#include <machine/machine_routines.h>
#include <security/mac_mach_internal.h>

#include <sys/kdebug.h>
#if BOARD_CONFIG_QSD8250_LEO
#include <libsa/string.h>
#include <libkern/OSAtomic.h>
extern int proc_selfpid(void);
extern void proc_name(int pid, char *buffer, int size);
/* One switch for every Leo bring-up trace (boot-arg leo_trace=1; default 0). */
extern int leo_trace;
/* run16 ASL diagnostic begin */
/* Sender bytes before descriptor copyin, with no IPC/map lock held. Diagnostic
 * reads may fail or race; never change the message, return code or dispatch. */
static volatile UInt32 ios6leo_asl_samples, ios6leo_asl_lsd_samples, ios6leo_asl_mi_samples;
static void ios6leo_asl_send_probe(const mach_msg_header_t *h)
{
    const mach_msg_body_t *body;
    mach_msg_ool_descriptor32_t d;
    char name[32] = {0}, text[193];
    unsigned char payload[1536];
    unsigned int size, offset, n, i;
    UInt32 used, limit;
    volatile UInt32 *counter;
    int error;
    if (!h || h->msgh_id != 118 ||
        !(h->msgh_bits & MACH_MSGH_BITS_COMPLEX) ||
        h->msgh_size < sizeof(*h) + sizeof(*body) + sizeof(d) ||
        task_has_64BitAddr(current_task())) return;
    proc_name(proc_selfpid(), name, sizeof(name));
    if (!strcmp(name, "SpringBoard")) { counter = &ios6leo_asl_samples; limit = 32; }
    else if (!strcmp(name, "lsd")) { counter = &ios6leo_asl_lsd_samples; limit = 12; }
    else if (!strcmp(name, "installd")) { counter = &ios6leo_asl_mi_samples; limit = 32; }
    else return;
    body = (const mach_msg_body_t *)(h + 1);
    if (body->msgh_descriptor_count != 1) return;
    memcpy(&d, body + 1, sizeof(d));
    if (d.type != MACH_MSG_OOL_DESCRIPTOR || !d.address || !d.size ||
        d.size > 0xffffffffU - d.address) return;
    used = *counter;
    if (used >= limit || !OSCompareAndSwap(used, used + 1, counter)) return;
    size = d.size < sizeof(payload) ? d.size : sizeof(payload);
    error = copyin((user_addr_t)d.address, payload, size);
    printf("LEOASL pid=%d sample=%u total=%u captured=%u copy-error=%d\n",
        proc_selfpid(), (unsigned int)(used + 1), d.size, error ? 0 : size, error);
    if (error) return;
    for (offset = 0; offset < size; offset += n) {
        n = size - offset;
        if (n > sizeof(text) - 1) n = sizeof(text) - 1;
        for (i = 0; i < n; i++) {
            unsigned char c = payload[offset + i];
            text[i] = c >= 32 && c <= 126 ? (char)c : '.';
        }
        text[n] = 0;
        printf("LEOASL pid=%d sample=%u offset=%u text=%s\n",
            proc_selfpid(), (unsigned int)(used + 1), offset, text);
    }
}
/* run16 ASL diagnostic end */
#endif
#if BOARD_CONFIG_ARMPBA8
#include <pexpert/pexpert.h>
#include <libsa/string.h>
#include <libkern/OSAtomic.h>
extern int proc_selfpid(void);
extern void proc_name(int pid, char *buffer, int size);

/* Header-only protocol boundaries. These IDs do not identify an XPC command. */
static volatile UInt32 ios7lab_xpc_lines, ios7lab_asl_lines;
static int ios7lab_boundary_trace(mach_msg_header_t *header)
{
    int enabled = 0, kind;
    char name[32] = {0};
    if (!header) return 0;
    if (header->msgh_id == 0x10000000 || header->msgh_id == 0x77303074)
        kind = 1;
    else if (header->msgh_id == 118)
        kind = 2;
    else return 0;
    if (!PE_parse_boot_argn("ios7lab_vmabi", &enabled, sizeof(enabled)) || enabled != 1)
        return 0;
    proc_name(proc_selfpid(), name, sizeof(name));
    if (kind == 1) {
        if (strcmp(name, "lsd") && strcmp(name, "installd")) return 0;
    } else {
        if (strcmp(name, "syslogd") && strcmp(name, "mstreamd") &&
            strcmp(name, "SpringBoard") && strcmp(name, "backboardd")) return 0;
    }
    return kind;
}
static void ios7lab_boundary_log(int kind, const char *stage, int id,
    mach_msg_size_t internal_size, mach_msg_size_t user_size,
    mach_msg_bits_t bits, mach_msg_option_t option, mach_msg_return_t result)
{
    volatile UInt32 *counter = kind == 1 ? &ios7lab_xpc_lines : &ios7lab_asl_lines;
    UInt32 limit = kind == 1 ? 32 : 16, used = *counter;
    /* One CAS attempt: strict line cap, drop a contended diagnostic, never wait. */
    if (used >= limit || !OSCompareAndSwap(used, used + 1, counter)) return;
    printf("IOS7LAB %s %s seq=%u pid=%d tid=%llu id=%d internal-size=%u converted-user-size=%u bits=%x option=%x result=%x\n",
        kind == 1 ? "XPCIPC" : "ASLIPC", stage, used + 1, proc_selfpid(),
        (unsigned long long)thread_tid(current_thread()), id, internal_size,
        user_size, bits, option, result);
}
/* Receive-only metadata from normalized kernel descriptors, before copyout. */
static volatile UInt32 ios7lab_xpc_descriptor_lines;
static void ios7lab_xpc_descriptor_log(ipc_kmsg_t kmsg)
{
    mach_msg_header_t *header;
    mach_msg_body_t *body;
    mach_msg_descriptor_t *descriptors;
    vm_offset_t begin, address;
    mach_msg_size_t available, base, count, inspected, i;
    unsigned int types[4] = {255, 255, 255, 255};
    unsigned int dispositions[4] = {0, 0, 0, 0};
    unsigned int scalars[4] = {0, 0, 0, 0};
    UInt32 used;
    char name[32] = {0};
    if (!kmsg || !kmsg->ikm_header) return;
    /* ikm_size excludes struct ipc_kmsg; headers may sit inside its buffer. */
    begin = (vm_offset_t)(kmsg + 1);
    address = (vm_offset_t)kmsg->ikm_header;
    if (address < begin || address - begin > kmsg->ikm_size) return;
    available = kmsg->ikm_size - (mach_msg_size_t)(address - begin);
    if (available < sizeof(mach_msg_header_t)) return;
    header = kmsg->ikm_header;
    if (header->msgh_id != 0x10000000 ||
        !(header->msgh_bits & MACH_MSGH_BITS_COMPLEX)) return;
    base = sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t);
    if (header->msgh_size < base || header->msgh_size > available) return;
    body = (mach_msg_body_t *)(header + 1);
    count = body->msgh_descriptor_count;
    /* Kernel copyin normalized every descriptor to the kernel union stride. */
    if (count > (header->msgh_size - base) / sizeof(mach_msg_descriptor_t)) return;
    proc_name(proc_selfpid(), name, sizeof(name));
    if (strcmp(name, "lsd")) return;
    used = ios7lab_xpc_descriptor_lines;
    if (used >= 8 || !OSCompareAndSwap(used, used + 1,
        &ios7lab_xpc_descriptor_lines)) return;
    inspected = count < 4 ? count : 4;
    descriptors = (mach_msg_descriptor_t *)(body + 1);
    for (i = 0; i < inspected; ++i) {
        types[i] = descriptors[i].type.type;
        switch (types[i]) {
        case MACH_MSG_PORT_DESCRIPTOR:
            dispositions[i] = descriptors[i].port.disposition;
            break;
        case MACH_MSG_OOL_DESCRIPTOR:
        case MACH_MSG_OOL_VOLATILE_DESCRIPTOR:
            scalars[i] = descriptors[i].out_of_line.size;
            break;
        case MACH_MSG_OOL_PORTS_DESCRIPTOR:
            dispositions[i] = descriptors[i].ool_ports.disposition;
            scalars[i] = descriptors[i].ool_ports.count;
            break;
        default:
            break;
        }
    }
    /* Only type/disposition and length/count: no port/object/address/payload. */
    printf("IOS7LAB XPCDESC RECEIVE-PRE-COPYOUT seq=%u pid=%d tid=%llu id=%d internal-size=%u count=%u inspected=%u d0=%u/%u/%u d1=%u/%u/%u d2=%u/%u/%u d3=%u/%u/%u\n",
        used + 1, proc_selfpid(), (unsigned long long)thread_tid(current_thread()),
        header->msgh_id, header->msgh_size, count, inspected,
        types[0], dispositions[0], scalars[0], types[1], dispositions[1], scalars[1],
        types[2], dispositions[2], scalars[2], types[3], dispositions[3], scalars[3]);
}

static int ios7lab_ls_trace(mach_msg_header_t *header)
{
    static unsigned int count;
    int enabled = 0;
    char name[32] = {0};
    if (!header || (header->msgh_id != 14007 && header->msgh_id != 14107) || count >= 32)
        return 0;
    if (!PE_parse_boot_argn("ios7lab_vmabi", &enabled, sizeof(enabled)) || enabled != 1)
        return 0;
    proc_name(proc_selfpid(), name, sizeof(name));
    if (strcmp(name, "SpringBoard") && strcmp(name, "lsd") && strcmp(name, "installd"))
        return 0;
    ++count;
    return 1;
}
static int ios7lab_checkin_trace(mach_msg_header_t *header)
{
    static unsigned int count;
    int enabled = 0;
    if (!header || (header->msgh_id != 6003000 && header->msgh_id != 6003001) || count >= 64)
        return 0;
    if (!PE_parse_boot_argn("ios7lab_syscalls", &enabled, sizeof(enabled)) || enabled != 1)
        return 0;
    ++count;
    return 1;
}
#endif


#ifndef offsetof
#define offsetof(type, member)  ((size_t)(&((type *)0)->member))
#endif /* offsetof */

/*
 * Forward declarations - kernel internal routines
 */

mach_msg_return_t mach_msg_send(
	mach_msg_header_t	*msg,
	mach_msg_option_t	option,
	mach_msg_size_t		send_size,
	mach_msg_timeout_t	send_timeout,
	mach_port_name_t	notify);

mach_msg_return_t mach_msg_receive(
	mach_msg_header_t	*msg,
	mach_msg_option_t	option,
	mach_msg_size_t		rcv_size,
	mach_port_name_t	rcv_name,
	mach_msg_timeout_t	rcv_timeout,
	void 			(*continuation)(mach_msg_return_t),
	mach_msg_size_t		slist_size);


mach_msg_return_t msg_receive_error(
	ipc_kmsg_t		kmsg,
	mach_vm_address_t	msg_addr,
	mach_msg_option_t	option,
	mach_port_seqno_t	seqno,
	ipc_space_t		space);

security_token_t KERNEL_SECURITY_TOKEN = KERNEL_SECURITY_TOKEN_VALUE;
audit_token_t KERNEL_AUDIT_TOKEN = KERNEL_AUDIT_TOKEN_VALUE;

mach_msg_format_0_trailer_t trailer_template = {
	/* mach_msg_trailer_type_t */ MACH_MSG_TRAILER_FORMAT_0,
	/* mach_msg_trailer_size_t */ MACH_MSG_TRAILER_MINIMUM_SIZE,
        /* mach_port_seqno_t */       0,
	/* security_token_t */        KERNEL_SECURITY_TOKEN_VALUE
};

/*
 *	Routine:	mach_msg_send
 *	Purpose:
 *		Send a message.
 *	Conditions:
 *		Nothing locked.
 *	Returns:
 *		MACH_MSG_SUCCESS	Sent the message.
 *		MACH_SEND_MSG_TOO_SMALL	Message smaller than a header.
 *		MACH_SEND_NO_BUFFER	Couldn't allocate buffer.
 *		MACH_SEND_INVALID_DATA	Couldn't copy message data.
 *		MACH_SEND_INVALID_HEADER
 *			Illegal value in the message header bits.
 *		MACH_SEND_INVALID_DEST	The space is dead.
 *		MACH_SEND_INVALID_NOTIFY	Bad notify port.
 *		MACH_SEND_INVALID_DEST	Can't copyin destination port.
 *		MACH_SEND_INVALID_REPLY	Can't copyin reply port.
 *		MACH_SEND_TIMED_OUT	Timeout expired without delivery.
 *		MACH_SEND_INTERRUPTED	Delivery interrupted.
 */

mach_msg_return_t
mach_msg_send(
	mach_msg_header_t	*msg,
	mach_msg_option_t	option,
	mach_msg_size_t		send_size,
	mach_msg_timeout_t	send_timeout,
	__unused mach_port_name_t	notify)
{
	ipc_space_t space = current_space();
	vm_map_t map = current_map();
	ipc_kmsg_t kmsg;
	mach_msg_return_t mr;
	mach_msg_size_t	msg_and_trailer_size;
	mach_msg_max_trailer_t	*trailer;

	if ((send_size < sizeof(mach_msg_header_t)) || (send_size & 3))
		return MACH_SEND_MSG_TOO_SMALL;

	if (send_size > MACH_MSG_SIZE_MAX - MAX_TRAILER_SIZE)
		return MACH_SEND_TOO_LARGE;
	
	msg_and_trailer_size = send_size + MAX_TRAILER_SIZE;

	kmsg = ipc_kmsg_alloc(msg_and_trailer_size);

	if (kmsg == IKM_NULL)
		return MACH_SEND_NO_BUFFER;

	(void) memcpy((void *) kmsg->ikm_header, (const void *) msg, send_size);

	kmsg->ikm_header->msgh_size = send_size;

	/* 
	 * reserve for the trailer the largest space (MAX_TRAILER_SIZE)
	 * However, the internal size field of the trailer (msgh_trailer_size)
	 * is initialized to the minimum (sizeof(mach_msg_trailer_t)), to optimize
	 * the cases where no implicit data is requested.
	 */
	trailer = (mach_msg_max_trailer_t *) ((vm_offset_t)kmsg->ikm_header + send_size);
	trailer->msgh_sender = current_thread()->task->sec_token;
	trailer->msgh_audit = current_thread()->task->audit_token;
	trailer->msgh_trailer_type = MACH_MSG_TRAILER_FORMAT_0;
	trailer->msgh_trailer_size = MACH_MSG_TRAILER_MINIMUM_SIZE;
	
	mr = ipc_kmsg_copyin(kmsg, space, map, option & MACH_SEND_NOTIFY);
	if (mr != MACH_MSG_SUCCESS) {
		ipc_kmsg_free(kmsg);
		return mr;
	}

	mr = ipc_kmsg_send(kmsg, option & MACH_SEND_TIMEOUT, send_timeout);
	if (mr != MACH_MSG_SUCCESS) {
	    mr |= ipc_kmsg_copyout_pseudo(kmsg, space, map, MACH_MSG_BODY_NULL);
	    (void) memcpy((void *) msg, (const void *) kmsg->ikm_header, 
			  kmsg->ikm_header->msgh_size);
	    ipc_kmsg_free(kmsg);
	}

	return mr;
}

/*
 *	Routine:	mach_msg_receive_results
 *	Purpose:
 *		Receive a message.
 *	Conditions:
 *		Nothing locked.
 *	Returns:
 *		MACH_MSG_SUCCESS	Received a message.
 *		MACH_RCV_INVALID_NAME	The name doesn't denote a right,
 *			or the denoted right is not receive or port set.
 *		MACH_RCV_IN_SET		Receive right is a member of a set.
 *		MACH_RCV_TOO_LARGE	Message wouldn't fit into buffer.
 *		MACH_RCV_TIMED_OUT	Timeout expired without a message.
 *		MACH_RCV_INTERRUPTED	Reception interrupted.
 *		MACH_RCV_PORT_DIED	Port/set died while receiving.
 *		MACH_RCV_PORT_CHANGED	Port moved into set while receiving.
 *		MACH_RCV_INVALID_DATA	Couldn't copy to user buffer.
 *		MACH_RCV_INVALID_NOTIFY	Bad notify port.
 *		MACH_RCV_HEADER_ERROR
 */

mach_msg_return_t
mach_msg_receive_results(void)
{
	thread_t          self = current_thread();
	ipc_space_t       space = current_space();
	vm_map_t          map = current_map();

	ipc_object_t      object = self->ith_object;
	mach_msg_return_t mr = self->ith_state;
	mach_vm_address_t msg_addr = self->ith_msg_addr;
	mach_msg_option_t option = self->ith_option;
	ipc_kmsg_t        kmsg = self->ith_kmsg;
	mach_port_seqno_t seqno = self->ith_seqno;
	mach_msg_trailer_size_t trailer_size;
#if BOARD_CONFIG_ARMPBA8
    int lab_receive = mr == MACH_MSG_SUCCESS && ios7lab_checkin_trace(kmsg->ikm_header);
    int lab_message_id = lab_receive ? kmsg->ikm_header->msgh_id : 0;
    int lab_ls_receive = mr == MACH_MSG_SUCCESS && ios7lab_ls_trace(kmsg->ikm_header);
    int lab_ls_receive_id = lab_ls_receive ? kmsg->ikm_header->msgh_id : 0;
    mach_msg_size_t lab_ls_internal_size = lab_ls_receive ? kmsg->ikm_header->msgh_size : 0;
    int lab_boundary_receive = mr == MACH_MSG_SUCCESS ? ios7lab_boundary_trace(kmsg->ikm_header) : 0;
    int lab_boundary_receive_id = lab_boundary_receive ? kmsg->ikm_header->msgh_id : 0;
    mach_msg_size_t lab_boundary_internal_size = lab_boundary_receive ? kmsg->ikm_header->msgh_size : 0;
    mach_msg_bits_t lab_boundary_receive_bits = lab_boundary_receive ? kmsg->ikm_header->msgh_bits : 0;
    if (lab_boundary_receive)
        ios7lab_boundary_log(lab_boundary_receive, "RECEIVE-PRE-COPYOUT", lab_boundary_receive_id,
            lab_boundary_internal_size, 0, lab_boundary_receive_bits, option, mr);
    if (lab_boundary_receive == 1)
        ios7lab_xpc_descriptor_log(kmsg);
    if (lab_ls_receive) {
        unsigned int descriptors = 0;
        if ((kmsg->ikm_header->msgh_bits & MACH_MSGH_BITS_COMPLEX) &&
            kmsg->ikm_header->msgh_size >= sizeof(mach_msg_header_t) + sizeof(mach_msg_body_t))
            descriptors = ((mach_msg_body_t *)(kmsg->ikm_header + 1))->msgh_descriptor_count;
        printf("IOS7LAB LSIPC RECEIVE pid=%d id=%d size=%u bits=%x descriptors=%u option=%x\n",
            proc_selfpid(), lab_ls_receive_id, kmsg->ikm_header->msgh_size,
            kmsg->ikm_header->msgh_bits, descriptors, option);
    }
    if (lab_receive)
        printf("IOS7LAB checkin RECEIVE pid=%d id=%d size=%u option=%x\n",
               proc_selfpid(), lab_message_id, kmsg->ikm_header->msgh_size, option);
#endif
#if defined(BOARD_CONFIG_QSD8250_LEO)
    int leo_ck = 0;
    /* run10 decisive probe: does backboardd RECEIVE the check-in msg (id ~6003000)?
     * If yes -> handler got it (MIG demux / reply issue). If never -> the worker
     * thread for the check-in dispatch source was never run (workqueue/sched). */
    if (__builtin_expect(leo_trace != 0, 0) && mr == MACH_MSG_SUCCESS && kmsg && kmsg->ikm_header) {
        extern void *get_bsdtask_info(task_t);
        extern char *proc_name_address(void *);
        extern int proc_pid(void *);
        void *leo_bsd = get_bsdtask_info(current_task());
        const char *n = leo_bsd ? proc_name_address(leo_bsd) : (char *)0;
        if (n && n[0]=='b'&&n[1]=='a'&&n[2]=='c'&&n[3]=='k'&&n[4]=='b'&&n[5]=='o'&&
            n[6]=='a'&&n[7]=='r'&&n[8]=='d'&&n[9]=='d'&&n[10]==0) {
            uint32_t id = kmsg->ikm_header->msgh_id;
            static unsigned int leo_rl;
            if (id == 6003000U || id == 6003001U)
                leo_ck = 1;
            if ((id >= 6003000U && id <= 6003100U) || leo_rl < 64) {
                leo_rl++;
                printf("LEORECV pid=%d tid=%llx id=%u size=%u bits=%x option=%x\n",
                       proc_pid(leo_bsd), (unsigned long long)thread_tid(self),
                       id, kmsg->ikm_header->msgh_size, kmsg->ikm_header->msgh_bits, option);
            }
        }
    }
#endif

	io_release(object);

	if (mr != MACH_MSG_SUCCESS) {

	  if (mr == MACH_RCV_TOO_LARGE ) {
	    if (option & MACH_RCV_LARGE) {
	      /*
	       * We need to inform the user-level code that it needs more
	       * space.  The value for how much space was returned in the
	       * msize save area instead of the message (which was left on
	       * the queue).
	       */
	      if (copyout((char *) &self->ith_msize,
			  msg_addr + offsetof(mach_msg_header_t, msgh_size),
			  sizeof(mach_msg_size_t)))
		mr = MACH_RCV_INVALID_DATA;
	      goto out;
	    }
		  
	    if (msg_receive_error(kmsg, msg_addr, option, seqno, space)
		== MACH_RCV_INVALID_DATA)
	      mr = MACH_RCV_INVALID_DATA;
	  }
	  goto out;
	}

	trailer_size = ipc_kmsg_add_trailer(kmsg, space, option, self, seqno, FALSE, 
			kmsg->ikm_header->msgh_remote_port->ip_context);
	/*
	 * If MACH_RCV_OVERWRITE was specified, try to get the scatter
	 * list and verify it against the contents of the message.  If
	 * there is any problem with it, we will continue without it as
	 * normal.
	 */
	if (option & MACH_RCV_OVERWRITE) {
		mach_msg_size_t slist_size = self->ith_scatter_list_size;
		mach_msg_body_t *slist;

		slist = ipc_kmsg_get_scatter(msg_addr, slist_size, kmsg);
		mr = ipc_kmsg_copyout(kmsg, space, map, slist);
		ipc_kmsg_free_scatter(slist, slist_size);
	} else {
		mr = ipc_kmsg_copyout(kmsg, space, map, MACH_MSG_BODY_NULL);
	}

#if BOARD_CONFIG_ARMPBA8
    /* Copyout may contract internal OOL descriptors. kmsg is still live here. */
    if (lab_ls_receive)
        printf("IOS7LAB LSIPC COPYOUT pid=%d tid=%llu id=%d internal-size=%u converted-user-size=%u result=%x\n",
            proc_selfpid(), (unsigned long long)thread_tid(self), lab_ls_receive_id,
            lab_ls_internal_size, mr == MACH_MSG_SUCCESS ? kmsg->ikm_header->msgh_size : 0, mr);
    if (lab_boundary_receive)
        ios7lab_boundary_log(lab_boundary_receive, "COPYOUT", lab_boundary_receive_id,
            lab_boundary_internal_size, mr == MACH_MSG_SUCCESS ? kmsg->ikm_header->msgh_size : 0,
            lab_boundary_receive_bits, option, mr);
#endif

	if (mr != MACH_MSG_SUCCESS) {
		if ((mr &~ MACH_MSG_MASK) == MACH_RCV_BODY_ERROR) {
			if (ipc_kmsg_put(msg_addr, kmsg, kmsg->ikm_header->msgh_size +
			   trailer_size) == MACH_RCV_INVALID_DATA)
				mr = MACH_RCV_INVALID_DATA;
		} 
		else {
			if (msg_receive_error(kmsg, msg_addr, option, seqno, space) 
						== MACH_RCV_INVALID_DATA)
				mr = MACH_RCV_INVALID_DATA;
		}
		goto out;
	}
	mr = ipc_kmsg_put(msg_addr,
			  kmsg,
			  kmsg->ikm_header->msgh_size + 
			  trailer_size);
 out:
#if defined(BOARD_CONFIG_QSD8250_LEO)
    /* run14: the check-in message exactly as user space sees it (header,
     * body, port descriptor, trailer), then trace this thread's next calls. */
    if (leo_ck) {
        extern thread_t leo_ck_thread;
        extern volatile unsigned int leo_ck_left;
        uint32_t w[24];
        int ce;

        bzero(w, sizeof(w));
        ce = copyin(msg_addr, (char *)w, sizeof(w));
        printf("LEOCKMSG mr=%x ce=%d addr=%llx w0-5=%08x %08x %08x %08x %08x %08x\n",
            mr, ce, (unsigned long long)msg_addr, w[0], w[1], w[2], w[3], w[4], w[5]);
        printf("LEOCKMSG body=%08x desc=%08x %08x %08x w10-13=%08x %08x %08x %08x\n",
            w[6], w[7], w[8], w[9], w[10], w[11], w[12], w[13]);
        printf("LEOCKMSG w14-23=%08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n",
            w[14], w[15], w[16], w[17], w[18], w[19], w[20], w[21], w[22], w[23]);
        leo_ck_thread = self;
        leo_ck_left = 60;
    }
#endif
#if BOARD_CONFIG_ARMPBA8
    if (lab_receive)
        printf("IOS7LAB checkin RECEIVE-RESULT pid=%d id=%d result=%x\n", proc_selfpid(), lab_message_id, mr);
    if (lab_ls_receive)
        printf("IOS7LAB LSIPC RECEIVE-RESULT pid=%d id=%d result=%x\n", proc_selfpid(), lab_ls_receive_id, mr);
    if (lab_boundary_receive)
        ios7lab_boundary_log(lab_boundary_receive, "RECEIVE-RESULT", lab_boundary_receive_id,
            lab_boundary_internal_size, 0, lab_boundary_receive_bits, option, mr);
#endif
	return mr;
}

mach_msg_return_t
mach_msg_receive(
	mach_msg_header_t	*msg,
	mach_msg_option_t	option,
	mach_msg_size_t		rcv_size,
	mach_port_name_t	rcv_name,
	mach_msg_timeout_t	rcv_timeout,
	void			(*continuation)(mach_msg_return_t),
	mach_msg_size_t		slist_size)
{
	thread_t self = current_thread();
	ipc_space_t space = current_space();
	ipc_object_t object;
	ipc_mqueue_t mqueue;
	mach_msg_return_t mr;

	mr = ipc_mqueue_copyin(space, rcv_name, &mqueue, &object);
 	if (mr != MACH_MSG_SUCCESS) {
		return mr;
	}
	/* hold ref for object */

	self->ith_msg_addr = CAST_DOWN(mach_vm_address_t, msg);
	self->ith_object = object;
	self->ith_msize = rcv_size;
	self->ith_option = option;
	self->ith_scatter_list_size = slist_size;
	self->ith_continuation = continuation;

	ipc_mqueue_receive(mqueue, option, rcv_size, rcv_timeout, THREAD_ABORTSAFE);
	if ((option & MACH_RCV_TIMEOUT) && rcv_timeout == 0)
		thread_poll_yield(self);
	return mach_msg_receive_results();
}

void
mach_msg_receive_continue(void)
{
	thread_t self = current_thread();

	(*self->ith_continuation)(mach_msg_receive_results());
}


/*
 *	Routine:	mach_msg_overwrite_trap [mach trap]
 *	Purpose:
 *		Possibly send a message; possibly receive a message.
 *	Conditions:
 *		Nothing locked.
 *	Returns:
 *		All of mach_msg_send and mach_msg_receive error codes.
 */

mach_msg_return_t
mach_msg_overwrite_trap(
	struct mach_msg_overwrite_trap_args *args)
{
  	mach_vm_address_t	msg_addr = args->msg;
	mach_msg_option_t	option = args->option;
	mach_msg_size_t		send_size = args->send_size;
	mach_msg_size_t		rcv_size = args->rcv_size;
	mach_port_name_t	rcv_name = args->rcv_name;
	mach_msg_timeout_t	msg_timeout = args->timeout;
	__unused mach_port_name_t notify = args->notify;
	mach_vm_address_t	rcv_msg_addr = args->rcv_msg;
        mach_msg_size_t		scatter_list_size = 0; /* NOT INITIALIZED - but not used in pactice */
	__unused mach_port_seqno_t temp_seqno = 0;
    
	mach_msg_return_t  mr = MACH_MSG_SUCCESS;
	vm_map_t map = current_map();
#if defined(BOARD_CONFIG_QSD8250_LEO)
	if (__builtin_expect(leo_trace != 0, 0)) { extern void ios6leo_checkin_probe(void); ios6leo_checkin_probe(); }
#endif
#if BOARD_CONFIG_ARMPBA8
    int lab_ls_send = 0, lab_ls_send_id = 0;
    int lab_boundary_send = 0, lab_boundary_send_id = 0;
    mach_msg_size_t lab_boundary_send_size = 0;
    mach_msg_bits_t lab_boundary_send_bits = 0;
#endif
	
	if (option & MACH_SEND_MSG) {
		ipc_space_t space = current_space();
		ipc_kmsg_t kmsg;

		mr = ipc_kmsg_get(msg_addr, send_size, &kmsg);
        
		if (mr != MACH_MSG_SUCCESS)
			return mr;

#if BOARD_CONFIG_QSD8250_LEO
        if (__builtin_expect(leo_trace != 0, 0)) ios6leo_asl_send_probe(kmsg->ikm_header);
#endif
#if BOARD_CONFIG_ARMPBA8
        int lab_send = ios7lab_checkin_trace(kmsg->ikm_header);
        int lab_send_id = lab_send ? kmsg->ikm_header->msgh_id : 0;
        lab_ls_send = ios7lab_ls_trace(kmsg->ikm_header);
        lab_ls_send_id = lab_ls_send ? kmsg->ikm_header->msgh_id : 0;
        lab_boundary_send = ios7lab_boundary_trace(kmsg->ikm_header);
        if (lab_boundary_send) {
            lab_boundary_send_id = kmsg->ikm_header->msgh_id;
            lab_boundary_send_size = kmsg->ikm_header->msgh_size;
            lab_boundary_send_bits = kmsg->ikm_header->msgh_bits;
            /* ipc_kmsg_get copied the normal sender header; copyin expands next. */
            ios7lab_boundary_log(lab_boundary_send, "SEND-PRE-COPYIN", lab_boundary_send_id,
                lab_boundary_send_size, 0, lab_boundary_send_bits, option, mr);
        }
        if (lab_ls_send)
            printf("IOS7LAB LSIPC SEND pid=%d id=%d size=%u destination-name=%x bits=%x option=%x receive-limit=%u\n",
                proc_selfpid(), lab_ls_send_id, kmsg->ikm_header->msgh_size,
                (unsigned)kmsg->ikm_header->msgh_remote_port, kmsg->ikm_header->msgh_bits,
                option, rcv_size);
        if (lab_send)
            printf("IOS7LAB checkin SEND pid=%d id=%d size=%u destination-name=%x bits=%x option=%x\n",
                   proc_selfpid(), lab_send_id, kmsg->ikm_header->msgh_size,
                   (unsigned)kmsg->ikm_header->msgh_remote_port, kmsg->ikm_header->msgh_bits, option);
#endif
		mr = ipc_kmsg_copyin(kmsg, space, map, option & MACH_SEND_NOTIFY);
		if (mr != MACH_MSG_SUCCESS) {
#if BOARD_CONFIG_ARMPBA8
            if (lab_send) printf("IOS7LAB checkin COPYIN-ERROR pid=%d id=%d result=%x\n", proc_selfpid(), lab_send_id, mr);
            if (lab_ls_send) printf("IOS7LAB LSIPC COPYIN-ERROR pid=%d id=%d result=%x\n", proc_selfpid(), lab_ls_send_id, mr);
            if (lab_boundary_send)
                ios7lab_boundary_log(lab_boundary_send, "COPYIN-ERROR", lab_boundary_send_id,
                    lab_boundary_send_size, 0, lab_boundary_send_bits, option, mr);
#endif
			ipc_kmsg_free(kmsg);
			return mr;
		}

#if BOARD_CONFIG_ARMPBA8
        if (lab_send) {
            ipc_port_t destination = (ipc_port_t)kmsg->ikm_header->msgh_remote_port;
            void *receiver_task = 0;
            mach_port_name_t receiver_name = 0;
            if (IP_VALID(destination)) {
                ip_lock(destination);
                if (ip_active(destination) && destination->ip_receiver_name) {
                    receiver_name = destination->ip_receiver_name;
                    receiver_task = destination->ip_receiver->is_task;
                }
                ip_unlock(destination);
            }
            printf("IOS7LAB checkin ROUTE id=%d receiver-task=%p receiver-name=%x\n",
                   lab_send_id, receiver_task, receiver_name);
        }
#endif
		mr = ipc_kmsg_send(kmsg, option & MACH_SEND_TIMEOUT, msg_timeout);
#if BOARD_CONFIG_ARMPBA8
        if (lab_send) printf("IOS7LAB checkin SEND-RESULT pid=%d id=%d result=%x\n", proc_selfpid(), lab_send_id, mr);
        if (lab_ls_send) printf("IOS7LAB LSIPC SEND-RESULT pid=%d id=%d result=%x\n", proc_selfpid(), lab_ls_send_id, mr);
        if (lab_boundary_send)
            ios7lab_boundary_log(lab_boundary_send, "SEND-RESULT", lab_boundary_send_id,
                lab_boundary_send_size, 0, lab_boundary_send_bits, option, mr);
#endif

		if (mr != MACH_MSG_SUCCESS) {
			mr |= ipc_kmsg_copyout_pseudo(kmsg, space, map, MACH_MSG_BODY_NULL);
			(void) ipc_kmsg_put(msg_addr, kmsg, kmsg->ikm_header->msgh_size);
			return mr;
		}
	}

	if (option & MACH_RCV_MSG) {
#if BOARD_CONFIG_ARMPBA8
        if (lab_ls_send)
            printf("IOS7LAB LSIPC RECEIVE-WAIT pid=%d request-id=%d receive-name=%x limit=%u option=%x\n",
                proc_selfpid(), lab_ls_send_id, rcv_name, rcv_size, option);
#endif
		thread_t self = current_thread();
		ipc_space_t space = current_space();
		ipc_object_t object;
		ipc_mqueue_t mqueue;

		mr = ipc_mqueue_copyin(space, rcv_name, &mqueue, &object);
		if (mr != MACH_MSG_SUCCESS) {
			return mr;
		}
		/* hold ref for object */

		/*
		 * 1. MACH_RCV_OVERWRITE is on, and rcv_msg is our scatter list
		 *    and receive buffer
		 * 2. MACH_RCV_OVERWRITE is off, and rcv_msg might be the
		 *    alternate receive buffer (separate send and receive buffers).
		 */
		if (option & MACH_RCV_OVERWRITE) 
			self->ith_msg_addr = rcv_msg_addr;
		else if (rcv_msg_addr != (mach_vm_address_t)0)
			self->ith_msg_addr = rcv_msg_addr;
		else
			self->ith_msg_addr = msg_addr;
		self->ith_object = object;
		self->ith_msize = rcv_size;
		self->ith_option = option;
		self->ith_scatter_list_size = scatter_list_size;
		self->ith_receiver_name = MACH_PORT_NULL;
		self->ith_continuation = thread_syscall_return;

		ipc_mqueue_receive(mqueue, option, rcv_size, msg_timeout, THREAD_ABORTSAFE);
		if ((option & MACH_RCV_TIMEOUT) && msg_timeout == 0)
			thread_poll_yield(self);
		return mach_msg_receive_results();
	}

	return MACH_MSG_SUCCESS;
}

/*
 *	Routine:	mach_msg_trap [mach trap]
 *	Purpose:
 *		Possibly send a message; possibly receive a message.
 *	Conditions:
 *		Nothing locked.
 *	Returns:
 *		All of mach_msg_send and mach_msg_receive error codes.
 */

mach_msg_return_t
mach_msg_trap(
	struct mach_msg_overwrite_trap_args *args)
{
	kern_return_t kr;
	args->rcv_msg = (mach_vm_address_t)0;

 	kr = mach_msg_overwrite_trap(args);
	return kr;
}
 

/*
 *	Routine:	msg_receive_error	[internal]
 *	Purpose:
 *		Builds a minimal header/trailer and copies it to
 *		the user message buffer.  Invoked when in the case of a
 *		MACH_RCV_TOO_LARGE or MACH_RCV_BODY_ERROR error.
 *	Conditions:
 *		Nothing locked.
 *	Returns:
 *		MACH_MSG_SUCCESS	minimal header/trailer copied
 *		MACH_RCV_INVALID_DATA	copyout to user buffer failed
 */
	
mach_msg_return_t
msg_receive_error(
	ipc_kmsg_t		kmsg,
	mach_vm_address_t	msg_addr,
	mach_msg_option_t	option,
	mach_port_seqno_t	seqno,
	ipc_space_t		space)
{
	mach_vm_address_t	context;
	mach_msg_trailer_size_t trailer_size;
	mach_msg_max_trailer_t	*trailer;

	context = kmsg->ikm_header->msgh_remote_port->ip_context;

	/*
	 * Copy out the destination port in the message.
 	 * Destroy all other rights and memory in the message.
	 */
	ipc_kmsg_copyout_dest(kmsg, space);

	/*
	 * Build a minimal message with the requested trailer.
	 */
	trailer = (mach_msg_max_trailer_t *) 
			((vm_offset_t)kmsg->ikm_header +
			round_msg(sizeof(mach_msg_header_t)));
	kmsg->ikm_header->msgh_size = sizeof(mach_msg_header_t);
	bcopy(  (char *)&trailer_template, 
		(char *)trailer, 
		sizeof(trailer_template));

	trailer_size = ipc_kmsg_add_trailer(kmsg, space, 
			option, current_thread(), seqno,
			TRUE, context);

	/*
	 * Copy the message to user space
	 */
	if (ipc_kmsg_put(msg_addr, kmsg, kmsg->ikm_header->msgh_size +
			trailer_size) == MACH_RCV_INVALID_DATA)
		return(MACH_RCV_INVALID_DATA);
	else 
		return(MACH_MSG_SUCCESS);
}
