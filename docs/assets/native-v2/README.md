# Native v2 physical UI evidence

These are eight 320x240 framebuffers rendered on the physical TI-84 Plus CE.
The guarded probe included the exact production `calculator-ce/src/main.c`
under a renamed entry point and called its actual UI renderers.

**All questions, solutions, history entries and network names are test fixtures.**
The images verify layout and rendering, not camera transport, AI accuracy,
WiFi discovery or authentication.

The probe decoded only after checking its session, source hash, completion flag,
and every frame's exact pixel count. Its program, launcher and AppVar were
read back and matched to recorded hashes before removal.

- [Menu](menu_scan_question.png)
- [Loading](loading.png)
- [Answer](answer.png), [Problem](problem.png), [Steps](steps.png)
- [History](history.png)
- [WiFi networks](wifi_networks.png), [Password editor](wifi_password.png)
- [Capture metadata](capture-info.json)
- [Production program transfer verification](native-install.json)
- [Build sizes and hashes](build-info.json)

Production `TIAICE.8xp` was separately installed in RAM and read back byte for
byte. Transfer alone does not verify the production entry point or direct
calculator-to-XIAO operation. The XIAO v2 image was built but still awaits the
manual BOOT/RESET step at this checkpoint.
