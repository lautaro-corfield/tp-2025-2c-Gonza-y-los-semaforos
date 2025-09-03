# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Architecture

This is a distributed operating system project implementing a query execution system with multiple components:

- **query_control**: Client that connects to Master, sends query execution requests
- **master**: Central coordinator that manages Workers and routes messages between Query Controls and Workers  
- **worker**: Processes queries and sends read/completion notifications back to Master
- **storage**: Storage component for data persistence
- **utils**: Shared utility library containing communication, logging, and configuration utilities

The system uses a Master-Worker architecture where:
1. Query Control connects to Master and sends query path + priority
2. Master assigns queries to available Workers
3. Workers execute queries and send read notifications and completion status back through Master
4. Master routes these messages to the appropriate Query Control

## Build System

Each module compiles independently using Make:

```bash
# To build any module
cd <module_name>
make           # Builds debug version (default)
make debug     # Builds with debug flags (-g -Wall -DDEBUG)
make release   # Builds optimized version (-O3)
make clean     # Cleans build artifacts
make test      # Builds and runs tests (requires cspecs)
```

The utils module builds as a static library (`libutils.a`) that other modules link against.

### Module Dependencies
- All executable modules depend on `utils` library
- Requires `so-commons-library` system dependency
- Build outputs go to `bin/` directory in each module
- Object files go to `obj/` directory

## Configuration

Each module uses `.config` files in their `src/` directory:
- query_control uses: `IP_MASTER`, `PUERTO_MASTER`, `PATH_QUERY`, `PRIORIDAD`, `LOG_LEVEL`
- master uses: `PUERTO_ESCUCHA` 
- Configuration loaded via `utils/config-file.h` utilities

## Communication Protocol

The system uses a TCP-based messaging protocol implemented in `utils/comunication/`:
- **Handshakes**: `HANDSHAKE_QC`/`HANDSHAKE_WORKER:id` → `HANDSHAKE_OK`
- **Query Assignment**: `QUERY_ID:n`, `PATH_QUERY:path`
- **Read Notifications**: `READ:qid:<File:Tag>:<Content>` → `QC_READ:<File:Tag>:<Content>`
- **Completion**: `FIN:qid:reason` → `QC_FIN:reason`

## Key Files to Understand

- `utils/src/utils/comunication/comunication.h`: Core TCP communication API
- `master/src/main.c`: Multi-threaded connection handling and message routing
- `query_control/src/main.c`: Client connection and message handling logic

## Development Workspace

Open `tp.code-workspace` in VS Code to work with all modules simultaneously.

## Deployment

Use the `so-deploy` script for Ubuntu Server deployment:
```bash
./deploy.sh -r=release -p=utils -p=query_control -p=master -p=worker -p=storage "tp-{año}-{cuatri}-{grupo}"
```