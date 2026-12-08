#include "minios/kernel.hpp"
#include "test.hpp"

using namespace minios;

int main() {
    TestStorage storage;
    Config config;
    config.ram = 3 * config.page_size;
    VirtualDisk disk(config, storage.name());
    for (const auto policy : {Replacement::Fifo, Replacement::Lru, Replacement::Clock}) {
        config.replacement = policy;
        VirtualMemory vm(config, disk);
        AddressSpace space{1, {}};
        vm.allocate(space, 1, 4);
        std::uint8_t value = 0;
        for (const auto vpn : {1u, 2u, 3u, 1u, 4u, 1u}) vm.read(space, config.address(vpn), &value, 1);
        const auto expected = policy == Replacement::Lru ? 4u : 5u;
        CHECK(vm.stats().faults == expected && vm.stats().replacements == expected - 3);
        CHECK(vm.resident() == 3 && vm.stats().swap_writes == 0);
        vm.clear(space);
        CHECK(vm.resident() == 0);
    }

    config.ram = config.page_size;
    {
        VirtualMemory vm(config, disk);
        AddressSpace a{1, {}}, b{2, {}};
        vm.allocate(a, 1, 1);
        vm.allocate(b, 1, 1, {9});
        vm.map(b, 2, std::make_shared<Page>(), false);
        const auto addr = config.address(1);
        std::uint8_t value = 77;
        vm.write(a, addr, &value, 1);
        vm.read(a, addr, &value, 1);
        CHECK(vm.stats().tlb_hits == 1);
        vm.flush_tlb();
        vm.read(b, addr, &value, 1);
        CHECK(value == 9 && vm.used_swap() == 1);
        vm.read(a, addr, &value, 1);
        CHECK(value == 77 && vm.stats().swap_reads == 1 && vm.stats().swap_writes == 1);
        try { vm.write(b, config.address(2), &value, 1); CHECK(false); } catch (const MemoryError&) {}
        try { vm.read(a, config.address(2) - 1, &value, 2); CHECK(false); } catch (const MemoryError&) {}
        vm.clear(a);
        vm.clear(b);
        CHECK(vm.resident() == 0 && vm.used_swap() == 0);
    }

    TestStorage kerneldisk;
    Kernel kernel(config, nullptr, kerneldisk.name());
    kernel.add_source("one", ".word value 37\nLOAD r1, value\nLOAD r2, value\nHALT");
    kernel.add_source("two", ".word value 81\nLOAD r1, value\nHALT");
    const auto a = kernel.spawn("one");
    const auto b = kernel.spawn("two");
    kernel.run();
    CHECK(kernel.thread(kernel.process(a).threads.front()).context.registers[2] == 37);
    CHECK(kernel.thread(kernel.process(b).threads.front()).context.registers[1] == 81);
    CHECK(kernel.memory().stats().faults == 2);
    CHECK(kernel.memory().stats().tlb_hits == 1);
    CHECK(kernel.memory().resident() == 0 && kernel.process(a).space.pages.empty());

    TestStorage full;
    config.swap_pages = 0;
    Kernel limited(config, nullptr, full.name());
    limited.add_source("full", "MOV r0, 7\nSTORE r0, 64\nSTORE r0, 128\nHALT");
    const auto pid = limited.spawn("full");
    limited.run();
    CHECK(limited.process(pid).status == -12 && limited.memory().resident() == 0);
}
