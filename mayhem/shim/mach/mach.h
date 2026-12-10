// Linux stand-in for <mach/mach.h>: the types splash's memory probes name, with
// calls that report failure so the code takes its "no host statistics" path.
#pragma once
#include <stdint.h>
typedef unsigned int mach_port_t;
typedef unsigned long vm_size_t;
typedef unsigned int mach_msg_type_number_t;
typedef int kern_return_t;
typedef unsigned int natural_t;
typedef int integer_t;
typedef integer_t *host_info64_t;
typedef integer_t *task_info_t;
typedef int host_flavor_t;
typedef natural_t task_flavor_t;
struct vm_statistics64 {
  natural_t free_count, speculative_count, external_page_count, purgeable_count, internal_page_count,
      compressor_page_count, inactive_count, active_count, wire_count;
  uint64_t total_uncompressed_pages_in_compressor;
};
typedef struct vm_statistics64 vm_statistics64_data_t;
struct task_vm_info {
  uint64_t phys_footprint, compressed, resident_size, virtual_size;
};
typedef struct task_vm_info task_vm_info_data_t;
#define HOST_VM_INFO64 4
#define HOST_VM_INFO64_COUNT ((mach_msg_type_number_t)(sizeof(vm_statistics64_data_t) / sizeof(integer_t)))
#define TASK_VM_INFO 22
#define TASK_VM_INFO_COUNT ((mach_msg_type_number_t)(sizeof(task_vm_info_data_t) / sizeof(natural_t)))
#define KERN_SUCCESS 0
#define KERN_FAILURE 5
static inline mach_port_t mach_host_self(void) { return 0; }
static inline mach_port_t mach_task_self(void) { return 0; }
static inline kern_return_t mach_port_deallocate(mach_port_t, mach_port_t) { return KERN_SUCCESS; }
static inline kern_return_t host_page_size(mach_port_t, vm_size_t *) { return KERN_FAILURE; }
static inline kern_return_t host_statistics64(mach_port_t, host_flavor_t, host_info64_t, mach_msg_type_number_t *) {
  return KERN_FAILURE;
}
static inline kern_return_t task_info(mach_port_t, task_flavor_t, task_info_t, mach_msg_type_number_t *) {
  return KERN_FAILURE;
}
