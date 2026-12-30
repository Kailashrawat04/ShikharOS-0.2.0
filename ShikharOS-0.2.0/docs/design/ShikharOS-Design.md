# ShikharOS | Architecture and build plan

**Design proposal · 29 December 2026 · x86-64**

ShikharOS is a working name for an original operating system. Our first goal is to enter a command in a Windows terminal and get an answer from our own kernel running in a virtual PC. This design contains no bootable image or test results.

The six diagrams use Mermaid. Edit the fenced blocks in a text editor and preview this file in a Mermaid-compatible Markdown viewer such as GitHub.

## 1. What runs where

A **modular monolithic kernel** combines the console, memory manager, file table and CPU support in one executable. Modules call each other through small C interfaces. All v0.1 modules run with full CPU privileges, so a driver bug can bring down the entire guest.

Windows runs the terminal. Ubuntu in WSL 2 hosts the build tools and QEMU. QEMU emulates a separate x86-64 PC with one virtual CPU and 256 MiB of RAM. Only the virtual PC boots ShikharOS.

```mermaid
flowchart TB
    T["Terminal in WSL 2"] <-->|"Characters"| Q["QEMU virtual serial port"]
    subgraph K["ShikharOS v0.1 kernel · Ring 0"]
        S["Serial driver"]
        M["Command monitor"]
        P["Physical page allocator"]
        F["Read-only file table"]
        X["CPU fault handlers"]
        S <--> M
        M -->|"mem"| P
        M -->|"ls or cat"| F
        X -->|"Emergency output"| S
    end
    Q <--> S
    C["Virtual CPU"] -->|"Exception"| X
```

### Module contracts

| Module | Responsibility | Rule to test |
| --- | --- | --- |
| Boot adapter | Convert Limine responses into an internal boot record. | Reject an unsupported protocol revision or unusable memory map before touching free RAM. |
| Serial console | Read and write characters on the emulated COM1 port. | Use polled I/O initially. Emergency output must work without the heap or interrupts. |
| CPU support | Install our global descriptor table (GDT) and interrupt descriptor table (IDT). | Keep external interrupts masked in v0.1. Log the exception vector and instruction address on fatal faults. |
| Physical memory | Track free 4 KiB frames with a bitmap. | Start with everything reserved. Release only aligned usable frames, excluding the bitmap and other live allocations. |
| File table | Map paths to fixed data and lengths compiled into the kernel. | List and read `/hello.txt`. Return an error for other paths. No disk writes. |
| Command monitor | Accumulate one input line, dispatch a built-in and print the result. | Cap lines at 127 bytes plus a terminator. Discard an oversized line through Enter and recover at the next prompt. |

## 2. Boot flow

OVMF is the virtual PC's UEFI firmware. Limine is the bootloader. It loads the ELF64 kernel and makes requested boot information available. Our code starts at `kmain`, the configured kernel entry point.

```mermaid
flowchart TD
    A["Start QEMU with OVMF"] --> B["Boot Limine from the ISO"]
    B --> C["Load kernel.elf and supply boot data"]
    C --> D["Enter kmain and start COM1"]
    D --> E{"Supported revision and valid memory map?"}
    E -->|"No"| F["Log the reason and halt"]
    E -->|"Yes"| G["Print SHIKHAR BOOT OK"]
    G --> H["Install CPU fault handlers"]
    H --> I["Track free pages and register files"]
    I --> J["Show prompt and read a line"]
    J --> K{"Valid command?"}
    K -->|"Yes"| L["Run built-in and print result"]
    K -->|"No"| M["Explain the error"]
    L --> J
    M --> J
```

At the first milestone the kernel stops after the success message. The remaining steps describe the full v0.1 path. If firmware or Limine cannot load the image, the kernel never reaches its logger. Inspect the VM display and boot configuration first.

Keep Limine's initial page tables and stack intact in v0.1. Use only memory explicitly reported as usable for allocation. Check offsets, lengths and arithmetic for overflow. If a direct-map address is needed, request the higher-half direct map from Limine and validate its response before use.

## 3. What a command does

Proposed v0.1 session

```text
SHIKHAR BOOT OK
shikhar> help
help  echo  mem  ls  cat
shikhar> ls
/hello.txt
shikhar> cat /hello.txt
Hello from ShikharOS!
shikhar> cat /missing
File not found
shikhar>
```

```mermaid
sequenceDiagram
    participant T as Terminal
    participant S as Serial driver
    participant M as Monitor
    participant F as File table
    T->>S: Type cat /hello.txt and press Enter
    S->>M: Supply bytes as the monitor polls
    M->>F: Look up /hello.txt
    alt Path exists
        F-->>M: Data and byte count
        M->>S: Print the file contents
    else Unknown path
        F-->>M: File not found
        M->>S: Print an error
    end
    M->>S: Print the next prompt
    S-->>T: Display output and prompt
```

| Command | v0.1 behavior |
| --- | --- |
| `help` | List the five commands. |
| `echo hello` | Print `hello` followed by a newline. |
| `mem` | Report usable and currently free physical memory in KiB. Firmware and kernel reservations reduce available memory. |
| `ls` | List the embedded file paths. |
| `cat /hello.txt` | Print the contents of the built-in text file. |

## 4. Development requirements

| Part | Choice | Purpose |
| --- | --- | --- |
| Host | Windows with Ubuntu in WSL 2 | Run Linux build tools alongside Windows. |
| Language | Freestanding C17 and small x86-64 assembly files (`.S`) | Implement the kernel and low-level CPU operations. |
| Toolchain | Clang, LLVM, LLD, GNU Make | Compile for x86-64, lay out the kernel with a linker script and automate builds. |
| Boot | OVMF, Limine, matching Limine protocol header | Boot the virtual machine and enter the 64-bit kernel. |
| Packaging | xorriso | Put the loader, configuration and kernel into a bootable ISO. |
| Execution | QEMU system emulator, PC machine, TCG | Emulate one virtual CPU, 256 MiB of RAM and a serial port. |
| Debugging | Serial log, GDB, llvm-readelf | Inspect the boot sequence, registers, symbols and ELF segments. |
| Supporting tools | Git, curl, build-essential, Python 3 | Manage source, obtain dependencies, compile host tools and run tests. |

A laptop with 16 GB of RAM has ample memory for this initial guest. The graphics card is outside the first release. Keep the project in the Ubuntu home directory and use an ISO file. Leave physical disks disconnected from QEMU.

### Optional host preparation

These commands install development tools only. If Ubuntu is already running under WSL 2, skip the PowerShell step. On a supported Windows installation without WSL, use an administrator PowerShell window, restart when prompted and finish the Ubuntu account setup.

```powershell
wsl --install -d Ubuntu
```

In Ubuntu, install and check the tools.

```bash
sudo apt update
sudo apt install build-essential git curl clang lld llvm xorriso qemu-system-x86 ovmf gdb python3
clang --version
ld.lld --version
qemu-system-x86_64 --version
```

The project will also need a pinned Limine release and compatible protocol header. Use the [official C template](https://github.com/Limine-Bootloader/limine-c-template) as a packaging reference. Record the exact dependencies in the project at implementation time. The commands above do not fetch the project, build an ISO or install ShikharOS.

### Planned project layout

| Path | Contents |
| --- | --- |
| `Makefile`, `linker.ld` | Build targets, the entry symbol and retained boot request sections. |
| `boot/limine.conf` | Boot menu and path to the kernel on the ISO. |
| `kernel/boot/` | Entry point, Limine requests and validation. |
| `kernel/arch/x86_64/` | Port I/O, CPU tables and exception entry stubs. |
| `kernel/drivers/` | Serial I/O. |
| `kernel/mm/` | Physical page bitmap and allocator. |
| `kernel/fs/` | Read-only embedded files. |
| `kernel/monitor/` | Line editing, parsing and built-in commands. |
| `kernel/lib/` | Freestanding memory, string and formatting routines. |
| `tests/` | Host tests and QEMU serial tests. |
| `user/` | Future user programs, introduced after v0.1. |

Compile with a bare-metal target such as `--target=x86_64-unknown-none-elf`, `-std=c17`, `-ffreestanding` and `-mno-red-zone`. Use the kernel code model for a higher-half image and avoid floating-point or SIMD code until CPU state is initialized. Link without the host runtime. Supply memory routines including `memcpy`, `memmove`, `memset` and `memcmp`. The full build command will also need the linker script and bootloader includes.

The proposed build produces `kernel.elf` with debug symbols and `shikhar.iso` for QEMU. Plan for `-machine pc -accel tcg -smp 1 -m 256M -serial stdio -monitor none -nic none` plus the OVMF firmware and ISO arguments. Exact firmware paths depend on the installed Ubuntu package.

## 5. Build order and acceptance tests

| Stage | Deliverable | Evidence required before moving on |
| --- | --- | --- |
| M1 · First boot | ELF kernel, bootable ISO and serial output | Automate three offline cold boots. Check the structured serial log for `SHIKHAR BOOT OK` once per boot, then halt. An invalid boot record in a test build must fail without the success marker. |
| M2 · Fault handling | GDT, IDT and exception stubs | In a dedicated test build, a deliberate invalid instruction logs vector 6 and the instruction address before halting. |
| M3 · Memory | Physical frame allocator | Allocate two distinct aligned frames, free both and recover the original free count. Verify no frame overlaps reserved regions. |
| M4 · v0.1 | Serial command monitor and read-only file table | Exercise all five commands. Check a missing path, an unknown command and a 128-byte line. The next `help` must still work. |
| M5 · v0.2 | User mode, timer, scheduler, process memory and system calls | Run a user program that prints a line. A separate faulting program must terminate without stopping the kernel or another runnable program. |

## 6. Beyond the kernel monitor

```mermaid
flowchart TD
    subgraph U["User space · Ring 3"]
        A["Shell process"]
        B["Test program"]
    end
    subgraph K["Kernel space · Ring 0"]
        C["System call entry and argument checks"]
        D["File and console services"]
        E["Process and memory manager"]
        F["Scheduler"]
        G["Device drivers"]
        C --> D
        C --> E
        E <--> F
        D --> G
    end
    A --> C
    B --> C
    H["Timer interrupt"] --> F
```

In v0.2, give each process its own user mappings and stack. Load small, statically linked ELF programs. Start with `read`, `write`, `open`, `close`, `exit` and `yield`. Validate user pointers, lengths and handles before accessing data. Keep kernel mappings supervisor-only and make the scheduler switch between runnable tasks. A kernel fault and a user process fault require different responses.

Later work can add a framebuffer console, keyboard input, persistent files on a disposable virtual disk, networking and eventually a window manager. Support for physical laptops needs a separate hardware plan.

## 7. Where the 32 requirements belong

**Status — proposed architecture.** Each numbered requirement below has an owner, an implementation plan and a future acceptance test. All numerical performance budgets, timing values and backup schedules are initial proposals. No feature has been deployed or measured.

### Release order

| Phase | What to build | Evidence to collect |
| --- | --- | --- |
| v0.1–0.2 | Start structured serial logs and integration tests (27, 30). Keep boot local. | Start QEMU three times with `-nic none` and no server. Archive each serial log and confirm the boot marker. |
| v0.3–0.5 | Add persistent storage, a desktop and keyboard input. Add offline backups (26), test the interface patterns (8–13) and retain the last working ISO (31). | Boot a restored test disk. Check desktop focus, layout and recovery with no network. |
| v0.6–0.7 | Add guest networking and a package client. Develop an optional web catalog independently on a Linux host. | Search and publish test packages. Exercise permissions, timeouts, retry behavior and service recovery before public use. |
| v1.0 candidate | Review all applicable evidence and retry failed tests. | Report offline boot results separately from API load tests, traces and restore drills. |

A **package catalog** gives the web requirements a concrete home. It lists packages and release notes, supports saved favorites and lets authorized publishers submit releases. The browser portal can run on a separate computer. The guest kernel never connects directly to Redis, PostgreSQL or a remote API. The initial OS requires neither an account nor an internet connection.

```mermaid
flowchart TD
    subgraph LOCAL["Offline ShikharOS"]
        K["Kernel in QEMU"] --> T["Serial logs"]
        T --> CI["Boot and command tests"]
        K --> D["Future desktop and local files"]
    end
    D -.->|"Optional user-space client"| L
    B["Web catalog in a browser"] -->|"HTTPS"| L
    subgraph SERVER["Optional hosted package catalog"]
        L["Load balancer and web proxy"] --> A["Stateless API replicas"]
        A --> R["Redis public cache"]
        A --> P["PostgreSQL and durable jobs"]
        P --> W["Background workers"]
        W --> O["Shared object storage"]
        A --> V["Traces and metrics"]
        W --> V
    end
```

### Suggested technologies for the online service

| Component | Proposed tools and scope |
| --- | --- |
| Browser | React, TypeScript and CSS for search, navigation, saved favorites and admin forms. |
| Network entry | HTTPS reverse proxy with Brotli support, rate limits, load balancing and readiness checks. |
| API | Node.js, Express and TypeScript. Apply authorization before writes or any private read. |
| Durable data | PostgreSQL for accounts, sessions, packages, releases, idempotency records and a job table. Keep original uploads and thumbnails in object storage. |
| Cache | Redis for shared public catalog results. Use a separate rate-limit store or gateway policy so a cache failure cannot turn off login protections. |
| Operations | OpenTelemetry spans and structured JSON logs. Use Prometheus histograms for latency and a build runner for QEMU and service integration tests. |

### A search with a cache failure

```mermaid
flowchart TD
    A["Search text settles for 250 ms"] --> B["Fetch a page from the API"]
    B --> C{"Public page found in Redis?"}
    C -->|"Yes"| D["Return the matching page"]
    C -->|"Miss or cache unavailable"| E["Run a bounded PostgreSQL query"]
    E --> F{"Query succeeded?"}
    F -->|"Yes"| G["Refresh cache if available"]
    G --> D
    F -->|"No"| H["Show a retry option"]
    D --> I{"Any matches?"}
    I -->|"Yes"| J["Render results and visible thumbnails"]
    I -->|"No"| K["Offer to clear filters"]
```

**Example contracts**

- `GET /api/packages?q=editor&limit=20` returns `items` and `nextCursor`. A fixed catalog version and a unique tie-breaker keep pagination consistent. A new publication invalidates cached pages. If the cursor version is stale, refresh the search.
- `PUT /api/me/favorites/{packageId}` saves the caller’s desired favorite state. If the server rejects the change, restore the last confirmed value.
- `POST /api/releases` requires a publisher authorized for that package and an `Idempotency-Key`. A transaction records one pending release, one job and the original response. Return HTTP 202 with a job ID. A retry with the same inputs returns the saved result. Reject a changed payload under the same key with HTTP 409.
- `GET /api/jobs/{id}` checks ownership or admin authorization before returning progress. Keep unpublished files private. Publish the new catalog version only after the required processing succeeds.

The web service is an optional project component. A package client will need its own update verification and recovery design before it can install software. A browser session never authorizes kernel operations.

## 8. Requirements and acceptance tests

Preserve the original numbering in tickets. Each row describes work to implement and verify. Proposed targets may be revised after collecting a baseline.

### Performance · Fast catalog searches

The browser should request only what the reader needs. The API should do a predictable amount of work even when the catalog grows.

| ID | Requirement | Component | Proposed design | Acceptance test |
| --- | --- | --- | --- | --- |
| 1 | Redis caching | Catalog API | Cache public results for 60 seconds by query, cursor, limit and catalog version. Change the version on publish. | Repeat a query to confirm a hit. Publish an edit and verify fresh results. Disable Redis and verify a database read. |
| 2 | Debounced search | Browser | Wait 250 ms after the last keystroke. Cancel earlier work and ignore any late response. | Type five letters 50 ms apart. Expect one request after the pause. An older response must never replace it. |
| 3 | Lazy images | Browser | Load visible thumbnails first. Defer images far below the screen until the reader scrolls near them. | Check the network log. A distant thumbnail loads on approach and the first visible image loads immediately. |
| 4 | WebP photos | Media worker | Generate WebP thumbnails from uploaded photos. Retain originals and offer a JPEG fallback. | Compare the same sample at equal dimensions. Verify the WebP is smaller and both formats display correctly. |
| 5 | API pagination | Catalog API | Use a stable cursor with a unique tie-breaker. Return 20 records by default and cap each page at 50. | Read a fixed set of 53 packages across three pages. Count 53 unique IDs and verify the last cursor is empty. |
| 6 | N+1 queries | PostgreSQL | Fetch packages and related author data in one join or two batched queries per page. | Measure cold reads for 5 and 50 results. Each should use at most two catalog queries, independent of page size. |
| 7 | Brotli compression | Web proxy | Compress public text assets when the client accepts br. Vary by Accept-Encoding and skip private responses. | Request one script with and without br support. Check the headers and verify identical decoded content. |

**When Redis is unavailable**

Use a short cache timeout and limit simultaneous database reads. The catalog can return a retry message under load. A cache outage must never interrupt a local boot.

[Redis cache-aside](https://redis.io/docs/latest/develop/use-cases/cache-aside/) · [HTTP content encoding](https://developer.mozilla.org/en-US/docs/Web/HTTP/Reference/Headers/Content-Encoding)

### User experience · A predictable interface

Start with the web catalog. The same interaction rules can guide a future desktop file browser once ShikharOS has graphics and input support.

| ID | Requirement | Component | Proposed design | Acceptance test |
| --- | --- | --- | --- | --- |
| 8 | Skeleton loaders | Search results | Show placeholders that match the final rows during a slow request. Announce the loading state once. | Delay the response for two seconds. Rows keep their size and the placeholders disappear on success or error. |
| 9 | Optimistic UI | Favorites | Update a favorite immediately. Keep the prior value until the server confirms the change. Wait for confirmation on sensitive actions. | Reject a save. The original favorite state returns, a clear error appears and the reader can retry. |
| 10 | Layout stability | Page layout | Reserve image dimensions and status space. Keep row heights stable while fonts and thumbnails arrive. | Throttle the connection and record layout shifts. Aim for a cumulative layout shift score of 0.10 or less. |
| 11 | Responsive layout | Page layout | Use a single column on narrow screens and a flexible grid on larger ones. Wrap long package names. | Check 360, 768 and 1440 pixel widths plus 200% zoom. Controls remain reachable without horizontal scrolling. |
| 12 | Empty states | Search and lists | Distinguish an empty catalog, zero matches and a network failure. Provide a useful action for each. | Test all three states. Offer browse guidance, a clear-filters action or a retry button as appropriate. |
| 13 | Page transitions | Navigation | Use a short fade between views. Keep keyboard focus predictable and respect reduced-motion preferences. | Navigate with the keyboard and go back. Check the selected item and scroll position. Reduced motion skips the fade. |

**Which changes can happen immediately?**

A favorite can be undone. Publishing a release, changing a role or installing a package must show a pending state until the responsible system confirms success.

[Layout stability](https://web.dev/articles/optimize-cls) · [Reduced motion](https://developer.mozilla.org/en-US/docs/Web/CSS/Reference/At-rules/@media/prefers-reduced-motion)

### Security · Accounts and access

These controls protect the hosted catalog. Its roles govern who can publish packages. They grant no privileges inside the guest kernel.

| ID | Requirement | Component | Proposed design | Acceptance test |
| --- | --- | --- | --- | --- |
| 14 | Argon2id | Password storage | Hash passwords with a maintained Argon2id library and unique salts. Start at 19 MiB, two iterations and one lane. Tune upward after testing. | Create two accounts with the same test password. Verify distinct hashes, successful sign-in and rejection of incorrect passwords. |
| 15 | Server-side keys | API and workers | Read provider keys from a server secret manager. Rotate credentials and redact secret values from logs. | Scan browser assets, logs and the ISO for a test secret. Expect no copies. Verify rotation without rebuilding the client. |
| 16 | Role-based access | API authorization | Enforce RBAC and resource ownership on each request. Deny by default. Reserve role changes for admins. | A reader cannot publish. A publisher can edit their own package only. An admin can assign roles. Check direct API calls. |
| 17 | SQL injection prevention | Data access | Bind query parameters and allow only known sort fields. Apply the same rule to queued database jobs. | Verify that names containing quotes are handled as data. Reject an unsupported sort field before querying. |
| 18 | Rate limiting | Gateway and API | Share limits across replicas. Limit login attempts by account and IP. Return HTTP 429 with Retry-After when the budget runs out. | Alternate requests across replicas. The limit still applies. An unrelated account on another network can continue. |
| 19 | Secure cookies | Browser sessions | Use HTTPS and a __Host- cookie with Secure, HttpOnly, SameSite=Strict and Path=/. Omit Domain. Require CSRF tokens for writes. | Inspect the cookie flags. Reject a write without a valid token. Rotate the session at login and revoke it at logout. |

**Keep permissions separate**

Check the role and resource owner before accepting a package edit. Only public data may enter the shared response cache. Account pages and session responses stay private.

[Passwords](https://cheatsheetseries.owasp.org/cheatsheets/Password_Storage_Cheat_Sheet.html) · [Secrets](https://cheatsheetseries.owasp.org/cheatsheets/Secrets_Management_Cheat_Sheet.html) · [Access](https://cheatsheetseries.owasp.org/cheatsheets/Authorization_Cheat_Sheet.html) · [SQL](https://cheatsheetseries.owasp.org/cheatsheets/SQL_Injection_Prevention_Cheat_Sheet.html) · [Rate limits](https://cheatsheetseries.owasp.org/cheatsheets/REST_Security_Cheat_Sheet.html) · [Cookies](https://cheatsheetseries.owasp.org/cheatsheets/Session_Management_Cheat_Sheet.html) · [CSRF](https://cheatsheetseries.owasp.org/cheatsheets/Cross-Site_Request_Forgery_Prevention_Cheat_Sheet.html)

### Scalability · Handling more traffic

Scale the API and the background workers independently. A busy thumbnail queue should leave enough capacity for someone to search the catalog.

| ID | Requirement | Component | Proposed design | Acceptance test |
| --- | --- | --- | --- | --- |
| 20 | Horizontal scaling | API and workers | Replicate the API as requests grow. Scale workers by queue age. Cap database connections across all replicas. | Compare one and two replicas on the same mix of requests. Two should handle more traffic within the same latency and error limits. |
| 21 | Job queue | Background jobs | Store jobs durably in PostgreSQL. Return a job ID for WebP conversion or indexing. Retry with backoff and isolate repeated failures. | Stop a worker during conversion. Another worker must finish the same job once, with one visible thumbnail. |
| 22 | Stateless servers | API replicas | Keep sessions, job state and retry records in PostgreSQL. Put images in shared object storage. Discard local state on restart. | Replace an API replica during a signed-in session. A different replica must return the same session and job status. |
| 23 | Load balancing | Web proxy | Distribute requests among ready replicas. Remove unhealthy ones and drain active requests before shutdown. | Fail one readiness check. Verify that traffic reaches healthy replicas and returns to the recovered one. |
| 24 | Circuit breakers | Dependency calls | Open the circuit after repeated storage failures. Fail quickly during a cooldown, then allow a limited recovery probe. | Simulate slow object storage. Verify that requests stop piling up, search remains usable and a successful probe restores access. |
| 25 | Idempotency keys | Publish API | Scope each key to the user and operation. Atomically save the request identity, release record, job and response. | Send the same publish request twice, including concurrently. Expect one release and one job. Reject changed content with the same key. |

**One publish request, one release**

If the connection drops after a commit, the publisher retries with the same key. The service returns the saved result. A worker also checks the job ID before writing its output.

[Queue-based load leveling](https://learn.microsoft.com/en-us/azure/architecture/patterns/queue-based-load-leveling) · [Circuit breakers](https://learn.microsoft.com/en-us/azure/architecture/patterns/circuit-breaker) · [Idempotent requests](https://docs.stripe.com/api/idempotent_requests)

### Reliability · Detecting and recovering from failures

Start with boot logs and integration tests in QEMU. Add backups, traces and deployment checks as persistent data and online services arrive.

| ID | Requirement | Component | Proposed design | Acceptance test |
| --- | --- | --- | --- | --- |
| 26 | Automatic backups | Storage and service | Schedule encrypted daily copies of PostgreSQL and uploaded media. Keep a separate copy. Back up the VM disk while powered off. | Restore monthly into an isolated environment. Compare record counts and sample files. Boot a restored test disk. |
| 27 | Structured logs | Kernel and API | Record stage, event and result on the serial port from M1. Use JSON logs with request and trace IDs on the server. | Parse both boot success and failure logs. Match one API error to its request. Verify that secrets and cookies are absent. |
| 28 | OpenTelemetry | API and workers | Propagate trace context across the API, database operations, job queue and worker. Exclude sensitive payloads. | Follow a publish request from the API to the worker using one trace. Confirm that spans show where a delay occurs. |
| 29 | API timeouts | Client and API | Set a 3 s request deadline, with shorter dependency limits. Cancel expired work. Retry only safe or deduplicated operations. | Delay a dependency beyond its limit. Expect a bounded error or fallback, released connections and no duplicate writes. |
| 30 | Integration tests | Build pipeline | Boot QEMU without a network. Add command tests at M4. Exercise catalog login, search and publishing against test services. | A missing boot marker, a failed command, an unauthorized publish that succeeds or a duplicate job must fail the build. |
| 31 | Auto rollback | Release pipeline | Reject a failing ISO before promotion. Automatically restore the prior service version if the trial deployment fails health checks. | Test a bad candidate in staging. Verify the working ISO stays available and the service returns to its prior version without data loss. |
| 32 | p95 API latency | Monitoring | Measure request duration by route across replicas. Compute the 95th percentile from combined histograms over five minutes. | Run the search test below. Trigger a slowdown. Expect an alert if p95 exceeds 300 ms for five minutes. Check it clears after recovery. |

**Proposed search target**

After warm-up, send 20 requests per second to the search API for five minutes. Aim for p95 ≤ 300 ms and fewer than 1% errors. These are targets to test before release.

[OWASP logging](https://cheatsheetseries.owasp.org/cheatsheets/Logging_Cheat_Sheet.html) · [OpenTelemetry context](https://opentelemetry.io/docs/concepts/context-propagation/) · [Prometheus histograms](https://prometheus.io/docs/practices/histograms/)


## Reference documentation

- [Microsoft · Set up WSL](https://learn.microsoft.com/en-us/windows/wsl/install)
- [Limine · Official C template, dependencies and ISO packaging](https://github.com/Limine-Bootloader/limine-c-template)
- [Limine · Boot protocol, memory map and CPU entry state](https://github.com/Limine-Bootloader/limine-protocol/blob/trunk/PROTOCOL.md)
- [Clang · Freestanding builds](https://clang.llvm.org/docs/UsersManual.html#freestanding-builds)
- [QEMU · PC emulation](https://www.qemu.org/docs/master/system/i386/pc.html), [launch options](https://www.qemu.org/docs/master/system/invocation.html) and [GDB debugging](https://www.qemu.org/docs/master/system/gdb.html)
- [Intel · x86 architecture manuals, including Volume 3 on system programming](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html)

