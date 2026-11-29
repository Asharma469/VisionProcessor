import optparse
import m5
from m5.objects import *

# Parse command line flags for the executable binary
parser = optparse.OptionParser()
parser.add_option('-c', '--cmd', default='hello_world', help='Binary to execute')
parser.add_option('--cpu-clock', default='800MHz',
                  help='CPU clock frequency (e.g. 800MHz)')
parser.add_option('--cpu-voltage', default='1.00V',
                  help='CPU supply voltage (e.g. 1.00V)')
parser.add_option('--num-cpus', type='int', default=1,
                  help='Number of CPU cores (1, 2, or 4)')
parser.add_option('--threads', type='int', default=1,
                  help='Benchmark thread/worker count')
parser.add_option('--profile', default='mixed',
                  help='Benchmark profile: egress, static, or mixed')
parser.add_option('--frames', type='int', default=5,
                  help='Number of benchmark frames')
parser.add_option('--repeats', type='int', default=2,
                  help='Compute repetitions per frame')
(options, args) = parser.parse_args()

if options.num_cpus not in (1, 2, 4):
    parser.error('--num-cpus must be 1, 2, or 4')
if options.threads not in (1, 2, 4):
    parser.error('--threads must be 1, 2, or 4')
if options.profile not in ('egress', 'static', 'mixed'):
    parser.error('--profile must be egress, static, or mixed')
if options.frames < 1:
    parser.error('--frames must be at least 1')
if options.repeats < 1:
    parser.error('--repeats must be at least 1')

# 1. Create the base System object
system = System()

# Set up Clock Domain (800 MHz @ 1.00V Nominal Operating Point)
system.voltage_domain = VoltageDomain(voltage=options.cpu_voltage)
system.clk_domain = SrcClockDomain(
    clock=options.cpu_clock,
    voltage_domain=system.voltage_domain
)
system.cpu_clk_domain = SrcClockDomain(
    clock=options.cpu_clock,
    voltage_domain=system.voltage_domain
)

# Memory Mode and Physical Address Ranges
system.mem_mode = 'timing'
system.mem_ranges = [AddrRange('512MiB')]

# 2. Instantiate the x86 In-Order Core (MinorCPU)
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
    assoc = 4
    tag_latency = 2
    data_latency = 2
    response_latency = 2
    mshrs = 8
    tgts_per_mshr = 4

system.membus = SystemXBar()

# 2. Instantiate one in-order core per requested TLP worker
system.cpu = [
    X86MinorCPU(cpu_id=cpu_id, clk_domain=system.cpu_clk_domain)
    for cpu_id in range(options.num_cpus)
]

for cpu in system.cpu:
    cpu.fetch1FetchLimit = 2
    cpu.executeIssueLimit = 2
    cpu.branchPred = BranchPredictor(
        conditionalBranchPred=TournamentBP(),
        btb=SimpleBTB(numEntries=2048)
    )
    cpu.icache = L1_ICache()
    cpu.dcache = L1_DCache()
    cpu.icache.cpu_side = cpu.icache_port
    cpu.dcache.cpu_side = cpu.dcache_port
    cpu.icache.mem_side = system.membus.cpu_side_ports
    cpu.dcache.mem_side = system.membus.cpu_side_ports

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
for cpu in system.cpu:
    cpu.createInterruptController()
    for interrupt in cpu.interrupts:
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
process.cmd = [
    options.cmd,
    '--threads',
    str(options.threads),
    '--frames',
    str(options.frames),
    '--repeats',
    str(options.repeats),
    '--profile',
    options.profile
]
for cpu in system.cpu:
    cpu.workload = process
    cpu.createThreads()

system.workload = SEWorkload.init_compatible(options.cmd)

# 9. Instantiate & Run Simulation
root = Root(full_system=False, system=system)
m5.instantiate()

print(f"Starting gem5 simulation for IFPU core running binary: {options.cmd}")
exit_event = m5.simulate()
print(f"Exiting @ tick {m5.curTick()} because {exit_event.getCause()}")