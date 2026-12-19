# Pong co-development record

[Szmazwidi](https://github.com/Szmazwidi) and OpenAI Codex jointly developed
the local Nothing Phone (2) port. This record credits Szmazwidi for
the device configuration, torch tests and sensor integration.
The table links the shared integration work to the historical commits
whose original Git author lists did not include that contribution.

This record preserves the historical commit objects. Authors of the
underlying Android, Linux and vendor changes retain their credit.
Original notices, references and sign-offs remain in the linked revisions.

The torch work preserves the LibreMobileOS Foundation notice and prior
camera extension work by Dhina17, bengris32 and John Galt. The sensor
commit packaged an archived patch without individual author metadata.
Our credit covers packaging, integration and qualification.

| Commit | Original Git author | Integration work |
| --- | --- | --- |
| [a9fe6434e25d](https://github.com/Szmazwidi/android_device_nothing_Pong/commit/a9fe6434e25dd3ce8c943edba11a8a64c8b27068) | OpenAI Codex | Pong: route 6.18 torch strength to the two active channels |
| [cd17b51cf439](https://github.com/Szmazwidi/android_device_nothing_Pong/commit/cd17b51cf4390cd2c3d0c1528bc8a58e76bbca76) | OpenAI Codex | Pong: publish the archived B06 sensor and RichTap lifecycle patch |
