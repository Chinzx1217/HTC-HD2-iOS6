# Native BSD network adapter handoff

The production adapter is xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoWiFiNetwork.h/.cpp. It uses the existing BSD ifnet KPI and the actual in-tree Ethernet plumbing functions. IONetworkingFamily85 source exists in this tree but is not linked/exported by this port, so the final adapter does not depend on it. No IOEthernetInterface/IO80211 registry class, Wi-Fi Settings ABI, link, address, IP lease, transmit completion or network connectivity is fabricated.

## Backend contract

Read the actual header for the C API. Version1 callback table is copied into the adapter; context stays owned by the caller.

- ready(context,actual_mac) must report verified live backend readiness and its real firmware MAC. The adapter rejects zero, multicast/broadcast and missing MACs. Locally administered unicast MACs are allowed only because ready supplies the actual hardware value.
- enable/disable gate data traffic only. Disable must discard its pending TX. It must not synchronously wait for a callback that is blocked on the adapter's lifecycle/data locks.
- transmit(context,frame,bytes) must perform a bounded, nonblocking COPY into the backend's real TX ring; no SDIO or CDC waits. Return0 copied/accepted,1 retry without consumption, negative for failure. RX/TX Ethernet frames are14..1514 bytes with no FCS and MTU1500.
- multicast/promiscuous callbacks are reserved; the adapter reports these modes unsupported. No multicast receive/IPv6 readiness is claimed.
- The backend's single-owner poll does actual SDIO work. Collect/copy RX, actual link and TX-credit observations while holding the backend lock, release it, then call receive_ethernet/physical_link/tx_ready. Never call into the adapter with a lock needed by enable/disable/transmit held.
- Suppress and drain external adapter callouts before calling stop. Do not use the handle after stop. Native asynchronous ifnet detach retains the softc until its final callback; quiesce has already disconnected it from backend context.

## Integration order

Call start only after BSD networking initialization and real firmware boot/MAC validation. provider is a reserved opaque argument and is not used to fabricate an IORegistry network service.

1. Open and verify the real session; create the wrapper/context and stable backend callback table.
2. leo_wifi_network_start(provider,&ops,context) attaches a real, initially administratively down Ethernet ifnet and plumbs PF_INET/ARP. It chooses the first free en0..en15, preserves existing interfaces, and uses the real MAC for its unique ID and sockaddr_dl.
3. leo_wifi_network_copy_name(handle,buffer,capacity) returns that immutable actual BSD name. Do not hardcode en0 in the launcher.
4. Associate with an explicitly selected SSID through actual firmware commands/events. Report genuine link events. An event before administrative up is cached without setting IFF_RUNNING.
5. Use the real rootfs ipconfig binary to request DHCP on the returned name. SIOCSIFFLAGS/SIOCSIFADDR invokes backend data enable. IFF_RUNNING and link-on are published only when administrative enable and the cached genuine physical event are both present.
6. Poll real RX and TX/credits; call the adapter outside backend locks. Validate actual DHCP exchange, address, route and bidirectional packets before claiming network access.
7. Before closing/powering off the backend, suppress/drain wrapper callouts, call stop, then close the real session. stop makes further native output/admin requests fail, flushes owned pending mbufs and disables backend data before initiating asynchronous ifnet detach.

Automatic configd interface discovery from IOKit, Wi-Fi Settings, DHCP success, DNS and connectivity have not been demonstrated by this adapter. The rootfs contains /usr/sbin/ipconfig; its real behavior must be validated on the eventual native ifnet. No launcher or existing source/build file is changed by this subtask.

## Actual packet and lifetime behavior

The BSD output callback owns every passed mbuf on every result, following kpi_interface.h. It validates size, coalesces fragmented chains into a fixed bounded staging buffer, and queues at most64 owned mbufs. Four backend attempts per pump bound the fast path. Backend retry preserves the exact owned packet; credit notification pumps it again. A full adapter queue returns ENOBUFS and frees only the new packet. Permanent failures and malformed chains are freed exactly once. Disable/link-down flush all queued mbufs.

RX allocates a real mbuf, copies the complete Ethernet frame, sets receive-if and original header pointer, then advances payload by14 before ifnet_input, matching the native Ethernet input convention. No data lock is held across input, so a local RX-induced response can reenter output safely. ifnet_input owns/frees the mbuf on every result.

The adapter registers the real Ethernet BPF attachment and calls bpf_tap_in/out. This is needed for native DHCP/BPF receive/transmit and packet inspection. Retry does not manufacture repeated output taps. Native DLIL automatically detaches BPF during ifnet teardown. The actual private dlil_post_msg prototype is copied exactly from this tree's net/dlil.h to avoid pulling its unexported classq include tree; all other network APIs use the current source headers.

There are separate lifecycle and short data locks. Lifecycle operations serialize real enable/disable and link-event publication. The data lock protects pending mbufs and the shared TX staging buffer. The backend must honour its nonblocking callback contract. A retained OSObject softc reference survives asynchronous detach; the final ifnet detach callback releases the ifnet allocation and that retained reference.

## Tests and limits

Run:

    python3 tools/wifi-network-tests/run.py

The test translation unit includes the ACTUAL production IOS6LeoWiFiNetwork.cpp, not a mirrored implementation. Host KPI mocks exercise ownership/lifetime and provide deliberate faults; they are not the real Darwin network stack or BCM firmware. clang++ uses ASan, UBSan, -Wall -Wextra -Werror. Apple host ASan does not support LeakSanitizer; explicit object/lock/ifnet/mbuf accounting checks teardown in every case. Tests cover invalid MAC/readiness/vtable, real ifnet parameters, free unit selection, no invented up/link, pre-up link caching, fragmented TX, backend retry/credit, bounded queue overflow, permanent errors, native RX header/payload layout, reentrant RX→TX, unsupported ioctls, MTU bounds, allocation/copy/input faults, partial lock init, all setup failures, backend enable failure, later MAC mismatch, and synchronous/asynchronous teardown including post-attach protocol failure.

The parent owns full ARM compilation, wrapper integration, QEMU/hardware validation and DHCP testing. Native ARM compilation passed before the final narrow BPF addition; the parent must compile the final version again.

archive-iokit preserves the superseded initial IOKit draft and its mocks unchanged, as explicitly requested. It is historical work, not the final adapter or active test. No user/preexisting files were deleted. .build contains generated host executables only.
