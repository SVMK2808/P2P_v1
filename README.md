# P2P_v1 — Educational P2P (BitTorrent‑like) in C++

This repository contains a minimal BitTorrent‑style peer‑to‑peer system written in modern C++ (C++17):

- A Tracker server that manages groups, users, shared files, and peer discovery
- A Client with a local peer server for piece exchange and a console command interface

It is built for learning/discussion purposes only and is not production‑ready.


## Repository layout

```
Krishna_P2P_2/
	tracker/                 # Tracker server
		Makefile
		tracker.cpp            # Tracker entrypoint
		tracker_info.txt       # Sample tracker endpoints (IP port per line)
		include/
			PeerInfo.h
			TrackerDatabase.h
			TrackerServer.h
			TrackerSync.h
		src/
			PeerInfo.cpp
			TrackerDatabase.cpp
			TrackerServer.cpp
			TrackerSync.cpp

	client/                  # CLI client and embedded peer server
		Makefile
		client.cpp             # Client entrypoint (usage/arg parsing)
		include/
			ClientSession.h
			CommandHandler.h
			Downloader.h
			PeerServer.h
			TrackerCommunicator.h
		src/
			ClientSession.cpp
			CommandHandler.cpp
			Downloader.cpp
			PeerServer.cpp
			TrackerCommunicator.cpp
```


## Features

- Tracker
	- User accounts: create_user, login, logout
	- Group lifecycle: create_group, join_group via owner approval, list_groups, list_requests, accept_request
	- File registry per group and peer discovery for downloads
	- Simple multi‑tracker database sync (peer‑to‑peer tracker replication) on a secondary port

- Client
	- Starts a local peer server that uploads file pieces to other peers
	- Splits uploads into 512 KB pieces and writes per‑file metadata under `meta/`
	- Rarest‑first piece selection, basic “tit‑for‑tat” peer throughput scoring
	- Bitfield probing from peers, multi‑threaded piece downloads, assembly to final file
	- Console commands to interact with the tracker and peers

Limitations: plaintext TCP, no encryption/auth for peer connections, no persistent storage of tracker DB, minimal validation, and platform‑specific hashing in the client (see notes below).


## Prerequisites

- OS: Linux or macOS (Tracker builds on both; Client builds out‑of‑the‑box on macOS; see Linux notes)
- Toolchain: g++/clang++ with C++17 and pthreads
- Make

Linux packages typically needed:

```bash
sudo apt update
sudo apt install -y build-essential
```

macOS: Xcode Command Line Tools are sufficient.


## Build

Build each component independently with Make.

Tracker:

```bash
make -C Krishna_P2P_2/tracker clean all
```

Client:

```bash
make -C Krishna_P2P_2/client clean all
```

Build artifacts:
- Tracker binary at `Krishna_P2P_2/tracker/tracker`
- Client binary at `Krishna_P2P_2/client/client`


### Linux build notes for the Client

The client currently uses Apple’s CommonCrypto headers (`<CommonCrypto/CommonDigest.h>`) for SHA‑1 hashing in `CommandHandler.cpp` and `Downloader.cpp`. This is available by default on macOS but not on Linux. On Linux, you have two options:

1) Build without hashing (quick test only)
	 - Replace the CommonCrypto usage with no‑op stubs or comment out the hashing sections in those two files. Pieces will transfer but integrity will not be verified.

2) Port hashing to OpenSSL (recommended)
	 - Install OpenSSL dev headers: `sudo apt install -y libssl-dev`
	 - Replace `#include <CommonCrypto/CommonDigest.h>` with `#include <openssl/sha.h>`
	 - Replace `CC_SHA1_Init/Update/Final` and `CC_SHA1` calls with `SHA_CTX`, `SHA1_Init/Update/Final`, and `SHA1(...)`
	 - Link flags are already sufficient for Linux in this repo (no extra `-lcrypto` is used because only header‑inline calls weren’t present; if you reference OpenSSL functions, add `-lcrypto` to the client `Makefile`).

Additionally, earlier versions missed a couple of C++ includes when using GCC/Clang:
- Ensure `#include <algorithm>` is present where `std::find_if` or `std::remove` are used
- Ensure `#include <atomic>` is present where `std::atomic` is used

These have been added for the tracker and client session in this repo; if you forked an older snapshot, add them accordingly.


## Configure trackers

Trackers are configured via a simple text file listing one tracker per line as `IP PORT`, for example:

```
127.0.0.1 8080
127.0.0.1 8081
```

The tracker executable also opens a background sync listener on `PORT+1000` (e.g., 9080/9081) to exchange database snapshots between trackers if both are alive.


## Run

### Start one or two trackers

In separate terminals (or background shells), run:

```bash
# Tracker 1
cd Krishna_P2P_2/tracker
./tracker tracker_info.txt 1

# Tracker 2 (optional, for sync demonstration)
cd Krishna_P2P_2/tracker
./tracker tracker_info.txt 2
```

Notes:
- Type `quit` then Enter in the tracker terminal to stop it gracefully.
- If you run both on one machine, keep the sample `127.0.0.1` entries and distinct ports.
- On different machines, put routable IPs in `tracker_info.txt` on both hosts.

### Start a client

The client takes the chosen tracker address in `IP:PORT` form plus the tracker info file for verification:

```bash
cd Krishna_P2P_2/client
./client 127.0.0.1:8080 tracker_info.txt
```

On startup the client:
- Detects its local IP based on reaching the tracker
- Starts an embedded peer server bound to an OS‑assigned port (printed as “Bound to port …”)
- Probes the tracker with a lightweight `list_groups` request
- Shows a prompt `>>` for interactive commands


## Client commands

User management:
- `create_user <user> <pass>`
- `login <user> <pass>`
- `logout`

Groups:
- `create_group <group_id>`
- `join_group <group_id>`                       — enqueue join request
- `list_requests <group_id>`                    — owner only; shows pending requests
- `accept_request <group_id> <user_id>`         — owner only; approve request
- `list_groups`

Files:
- `upload_file <file_path> <group_id>`          — splits into 512 KB pieces under `./pieces/` and creates `./meta/<group>_<name>.meta`, then registers with tracker using your `<IP> <port>`
- `list_files <group_id>`
- `download_file <group_id> <file_name>`        — discovers peers from tracker, queries bitfields, downloads in parallel, assembles to current directory
- `stop_share <group_id> <file_name>`           — unregister your peer for that file
- `show_downloads`                              — shows `[D]`ownloading and `[C]`ompleted for the logged‑in user

Session:
- `quit`                                        — exits the client


## Typical single‑machine demo

1) Start a tracker: `./tracker tracker_info.txt 1`
2) Start two clients in two terminals: `./client 127.0.0.1:8080 tracker_info.txt`
3) In Client A:
	 - `create_user alice pass`
	 - `login alice pass`
	 - `create_group g1`
	 - `upload_file /path/to/smallfile.txt g1`
4) In Client B:
	 - `create_user bob pass`
	 - `login bob pass`
	 - `join_group g1`
5) Back in Client A (as group owner):
	 - `list_requests g1`
	 - `accept_request g1 bob`
6) In Client B:
	 - `list_files g1`
	 - `download_file g1 smallfile.txt`

The assembled file is written to the current working directory of the client.


## Networking and ports

- Tracker listens on the `PORT` from `tracker_info.txt`
- Tracker sync uses `PORT+1000`
- Client peer server binds to an available port (printed on start) and communicates that to the tracker on `upload_file`
- All traffic is plaintext TCP


## Troubleshooting

- Build errors mentioning `std::atomic` or `std::remove`/`std::find_if`:
	- Ensure the code includes `<atomic>` and `<algorithm>` in the respective files (the repository includes these fixes for the tracker and client session)

- Linux client won’t compile due to `CommonCrypto/CommonDigest.h`:
	- Port to OpenSSL (`<openssl/sha.h>`) and add `-lcrypto` to the client `Makefile`, or temporarily disable hashing for a quick demo

- “bind: Address already in use” when starting tracker:
	- Another process is using that port; change the port in `tracker_info.txt` or stop the other process

- Clients can’t connect to tracker on different hosts:
	- Check firewalls/ingress rules for the tracker port and ensure `tracker_info.txt` has the reachable IP

- No peers returned by tracker on `download_file`:
	- Make sure at least one client uploaded the file in that group and is still running with its peer server active


## Notes and attribution

- File piece size is fixed at 512 KiB; metadata is stored under `./meta/` and piece files under `./pieces/`
- Multi‑tracker sync only merges the in‑memory file/peer registry and is best‑effort
- The `AOS_assignment_3_M24.pdf` in the repository is the original assignment context for this project


## License

No explicit license is provided. The code is intended for educational use only.
