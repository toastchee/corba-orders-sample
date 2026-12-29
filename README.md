# CORBA order sample (TAO)

    client --place_order--> order_server --reserve--> inventory_server
    client <--status_changed-- order_server

All of them find each other through the Naming Service (`tao_cosnaming`).

## Run it

Build TAO first if `../tao` doesn't exist yet (see [TAO](#tao) below).
Then build with `make`, and use one terminal tab each, in this order:

    ./run.sh naming
    ./run.sh inventory
    ./run.sh orders
    ./run.sh client widget 2

`./run.sh names` lists what is registered. Ctrl+C stops a component.
`make test` checks everything automatically on separate ports.

Stock starts at 10 widgets and 3 gadgets and lives in memory.

## Files

- `idl/Orders.idl`: the interfaces between components
- `src/`: the two servers, the client, and shared helpers
- `run.sh`: all addresses and ORB options

## Surviving restarts

Either server can restart or crash without restarting the other. That needs:

- a persistent POA with a fixed object ID (`activate_persistent` in `src/common.h`)
- a fixed port (`run.sh`): naming 2809, inventory 9001, orders 9002

The Naming Service can restart too: it saves its names in `data/names`. To start
with an empty list, stop it and delete that folder. Servers that are no longer
running stay listed.

## Inventory in Kubernetes

Everything else still runs on the Mac. Don't run `./run.sh inventory` as well.
The `kubectl` commands name Docker Desktop's cluster, so they never reach
whatever cluster your current context points at.

    docker build --target inventory -t corba-inventory:v1 .
    ./run.sh naming                        # first tab
    kubectl --context docker-desktop apply -f k8s/inventory.yaml    # instead of ./run.sh inventory
    ./run.sh orders                        # second tab
    ./run.sh client widget 2

How the two sides find each other:

- Mac to pod: Inventory advertises 127.0.0.1:9001, where its Service appears.
- Pod to Mac: the Naming Service advertises a second address,
  host.docker.internal:2810, that works from inside a pod.

`kubectl --context docker-desktop delete -f k8s/inventory.yaml` removes it.

## Known limitations

- Stock and order numbers live in memory, so they reset with their server.
- The Mac programs listen on 127.0.0.1 only, but Docker Desktop opens the pod's
  port 9001 on every network interface while the Service exists.
- Calls have no timeout, so a lost connection can block an order for minutes.

## TAO

`make` and `run.sh` expect ACE+TAO 8.0.8 built in `../tao`, next to this
folder. Use `make TAO_HOME=/path` and `TAO_HOME=/path ./run.sh` for another place.
The Docker image builds its own Linux copy of TAO (first stage of the
`Dockerfile`), so a Mac build is only needed for the programs that run on the Mac.

### What the sample uses from TAO

| Used by | File in `../tao` |
| --- | --- |
| `make` (IDL compiler) | `bin/tao_idl`, `bin/ace_gperf` |
| `make` (headers and libraries) | `ace/`, `TAO/`, `TAO/orbsvcs/`, `lib/*.dylib` |
| `./run.sh naming` | `TAO/orbsvcs/Naming_Service/tao_cosnaming` |
| `./run.sh names`, `make test` | `bin/tao_nslist` |

The programs find the libraries through an rpath set at link time, so there is
no need to set `DYLD_LIBRARY_PATH`. If you move `../tao`, run `make clean all`.

### Building it

It needs Xcode's command-line tools (`xcode-select --install`), about 250 MB of
disk, and 10-30 minutes. Run these from the folder that holds this one, all in
the same terminal, because the later steps need the variables from `export`:

    # 1. Download and check the source
    curl -L -o ACE+TAO-src-8.0.8.tar.bz2 \
      'https://github.com/DOCGroup/ACE_TAO/releases/download/ACE%2BTAO-8_0_8/ACE%2BTAO-src-8.0.8.tar.bz2'
    shasum -a 256 ACE+TAO-src-8.0.8.tar.bz2
    # must print 803747be9aecc45f0530a5beff8617a6afff7e48e1c9f59a127a2fc3869c8528

    # 2. Unpack into ./tao
    mkdir tao && tar xjf ACE+TAO-src-8.0.8.tar.bz2 -C tao --strip-components=1
    export ACE_ROOT=$PWD/tao TAO_ROOT=$PWD/tao/TAO MPC_ROOT=$PWD/tao/MPC

    # 3. Tell ACE it is on macOS, and to build without debug info
    echo '#include "ace/config-macosx.h"' > $ACE_ROOT/ace/config.h
    printf 'debug = 0\noptimize = 1\ninclude $(ACE_ROOT)/include/makeinclude/platform_macosx.GNU\n' \
      > $ACE_ROOT/include/makeinclude/platform_macros.GNU

    # 4. Generate makefiles for just the parts this sample needs
    cd $TAO_ROOT
    cp ../../corba-orders-sample/docker/lab-linux.mwc lab.mwc
    sed -i '' 's|^  orbsvcs/Naming_Service$|&\n  utils/nslist|' lab.mwc
    perl $ACE_ROOT/bin/mwc.pl -type gnuace lab.mwc

    # 5. Compile (dependencies such as libACE, libTAO and tao_idl come along)
    make -j$(sysctl -n hw.ncpu) Naming_Service nslist 2>&1 | tee build.log

What the steps do:

- **Step 3**: `config.h` and `platform_macros.GNU` are the two files every ACE
  build needs, one for the C++ code and one for the makefiles.
  `platform_macosx.GNU` picks settings from the macOS version, and for anything
  newer than macOS 12 it falls back to the macOS 12 (Monterey) ones, the newest
  TAO has. They work on current macOS with Apple clang.
- **Step 4**: `mwc.pl` (MPC) turns a workspace file into makefiles. The full TAO
  workspace takes hours, so `lab.mwc` lists only what the sample uses. It is the
  containers' list from `docker/lab-linux.mwc` plus `utils/nslist`, which builds
  `tao_nslist` for `./run.sh names` and `make test`. Without it, `make test`
  fails with "naming did not start".
- **Step 5**: `Naming_Service` and `nslist` are targets in the generated
  `GNUmakefile`. Building them also builds every library and tool they depend
  on, including the IDL compiler that this sample's `make` runs.

### Checking the build

From the folder that holds this one:

    ls tao/bin/tao_idl tao/bin/tao_nslist tao/TAO/orbsvcs/Naming_Service/tao_cosnaming
    ls tao/lib/libTAO_CosNaming.dylib tao/lib/libTAO_PortableServer.dylib

Then `cd corba-orders-sample && make && make test`.

### When it goes wrong

- **The build stopped partway**: run the step 5 `make` again; it carries on where
  it stopped. Look for the first `error:` in `$TAO_ROOT/build.log`, not the last.
- **`make: *** No rule to make target 'Naming_Service'`**: step 4 did not run, or
  ran outside `$TAO_ROOT`.
- **`ace/config.h` not found, or wrong platform settings**: the step 3 files are
  missing, or `ACE_ROOT` was not exported in this terminal.
- **`xcrun: error: invalid active developer path`**: install the command-line
  tools with `xcode-select --install`, or after a macOS update, again.
- **`make test` says "naming did not start"**: `tao_nslist` was not built. Add
  `utils/nslist` to `lab.mwc` and repeat steps 4 and 5.
- **`dyld: Library not loaded`** when starting a program: `../tao` moved or was
  rebuilt somewhere else. Run `make clean all` here.
- **Start over**: delete the `tao` folder and repeat from step 2. The download
  can be reused.
