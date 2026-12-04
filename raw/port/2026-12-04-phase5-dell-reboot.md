# Phase 5: Dell worker after a reboot

> Source: project work log (this repository)
> Collected: 2026-12-04
> Published: 2026-12-04

- The Dell's owner rebooted it with the autostart in place. With the host server stopped, T:ocworker.log showed the boot-started worker retrying: "link: connect failed (Could not connect to server)" and "link: reconnecting in 3 s".
- With the scratch server and the LAN forward started again, the server showed dell5 online after 5 s, and T:ocworker.log held `link: welcomed as "dell5" (reconnect)`. Both were stopped afterwards.
