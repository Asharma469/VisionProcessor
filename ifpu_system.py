import optparse
import m5
from m5.objects import *

# Parse command line flags for the executable binary
parser = optparse.OptionParser()
parser.add_option('-c', '--cmd', default='hello_world', help='Binary to execute')
(options, args) = parser.parse_args()

# 1. Create the base System object
system = System()

# Set up Clock Domain (600 MHz @ 0.90V Nominal Operating Point)
system.voltage_domain = VoltageDomain(voltage='0.90V')
system.clk_domain = SrcClockDomain(clock='600MHz', voltage_domain=system.voltage_domain)

# Memory Mode and Physical Address Ranges
system.mem_mode = 'timing'
system.mem_ranges = [AddrRange('512MiB')]

# 2. Instantiate the x86 In-Order Core (MinorCPU)
system.cpu = X86MinorCPU()
system.cpu.fetch1FetchLimit = 2   # Dual-issue in-order
system.cpu.executeIssueLimit = 2

# 3. Define Custom 16 KB 2-Way Set-Associative L1 Caches
class L1_ICache(Cache):
    size = '16KiB'
    assoc = 2
    tag_latency = 2
    data_latency = 2
    response_latency = 2
    mshrs = 4
    tgts_per_mshr = 2

class L1_DCache(Cache):
    size = '16KiB'
    assoc = 2
    tag_latency = 2
    data_latency = 2
    response_latency = 2
    mshrs = 4
    tgts_per_mshr = 2

system.cpu.icache = L1_ICache()
system.cpu.dcache = L1_DCache()

# Connect L1 Caches to CPU Ports
system.cpu.icache.cpu_side = system.cpu.icache_port
system.cpu.dcache.cpu_side = system.cpu.dcache_port

# 4. Create System Crossbar & Connect Caches
system.membus = SystemXBar()
system.cpu.icache.mem_side = system.membus.cpu_side_ports
system.cpu.dcache.mem_side = system.membus.cpu_side_ports

# 5. Add Decoupled 256 KB Scratchpad Memory (Non-Coherent Crossbar)
system.scratchpad_bus = NoncoherentXBar(
    forward_latency=1,
    response_latency=1,
    frontend_latency=1,
    width=16
)
system.scratchpad = SimpleMemory(
    range=AddrRange(start='512MiB', size='256KiB'),
    latency='2ns'
)
system.scratchpad.port = system.scratchpad_bus.mem_side_ports
system.scratchpad_bus.cpu_side_ports = system.membus.mem_side_ports

# 6. Interrupt Controller & System Port
system.cpu.createInterruptController()
for interrupt in system.cpu.interrupts:
    interrupt.pio = system.membus.mem_side_ports
    interrupt.int_requestor = system.membus.cpu_side_ports
    interrupt.int_responder = system.membus.mem_side_ports
system.system_port = system.membus.cpu_side_ports

# 7. Main Memory Controller (LPDDR4)
system.mem_ctrl = MemCtrl()
system.mem_ctrl.dram = DDR4_2400_16x4(range=system.mem_ranges[0])
system.mem_ctrl.port = system.membus.mem_side_ports

# 8. Setup Workload Process
process = Process()
process.cmd = [options.cmd]
system.cpu.workload = process
system.cpu.createThreads()

system.workload = SEWorkload.init_compatible(options.cmd)

# 9. Instantiate & Run Simulation
root = Root(full_system=False, system=system)
m5.instantiate()

print(f"Starting gem5 simulation for IFPU core running binary: {options.cmd}")
exit_event = m5.simulate()
print(f"Exiting @ tick {m5.curTick()} because {exit_event.getCause()}")