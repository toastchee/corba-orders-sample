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
It uses TAO's macOS 12 build settings, the newest it has. The Docker image
builds its own Linux copy of TAO, so this is only for the programs on the Mac.

To build it, from the folder that holds this one. It needs Xcode's command-line
tools (`xcode-select --install`) and takes about 10-30 minutes:

    curl -L -o ACE+TAO-src-8.0.8.tar.bz2 \
      'https://github.com/DOCGroup/ACE_TAO/releases/download/ACE%2BTAO-8_0_8/ACE%2BTAO-src-8.0.8.tar.bz2'
    shasum -a 256 ACE+TAO-src-8.0.8.tar.bz2
    # must print 803747be9aecc45f0530a5beff8617a6afff7e48e1c9f59a127a2fc3869c8528
    mkdir tao && tar xjf ACE+TAO-src-8.0.8.tar.bz2 -C tao --strip-components=1
    export ACE_ROOT=$PWD/tao TAO_ROOT=$PWD/tao/TAO MPC_ROOT=$PWD/tao/MPC
    echo '#include "ace/config-macosx.h"' > $ACE_ROOT/ace/config.h
    printf 'debug = 0\noptimize = 1\ninclude $(ACE_ROOT)/include/makeinclude/platform_macosx.GNU\n' \
      > $ACE_ROOT/include/makeinclude/platform_macros.GNU
    cd $TAO_ROOT
    cp ../../corba-orders-sample/docker/lab-linux.mwc lab.mwc
    sed -i '' 's|^  orbsvcs/Naming_Service$|&\n  utils/nslist|' lab.mwc
    perl $ACE_ROOT/bin/mwc.pl -type gnuace lab.mwc
    make -j$(sysctl -n hw.ncpu) Naming_Service nslist

`lab.mwc` lists only the parts of TAO this sample uses. It is the containers'
list from `docker/lab-linux.mwc` plus `utils/nslist`, which builds `tao_nslist`
for `./run.sh names` and `make test`.

If something goes wrong:

- The build stopped partway: run the last `make` again, from `$TAO_ROOT` with
  the variables exported. It carries on where it stopped.
- `make test` says "naming did not start": `tao_nslist` wasn't built. Check
  that `lab.mwc` has `utils/nslist`, then rerun the last two commands.
- "Library not loaded" when starting a program: `../tao` moved. Run
  `make clean all` here.
