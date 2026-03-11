/** @file
 * Copyright (c) 2024, RISC-V International. All rights reserved.
 * SPDX-License-Identifier : Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 **/

#include "val/include/bsa_acs_val.h"
#include "val/include/val_interface.h"
#include "val/include/bsa_acs_memory.h"
#include "val/include/bsa_acs_iommu.h"
#include "val/include/riscv_iommu_regs.h"

#define TEST_NUM   (ACS_IOMMU_TEST_NUM_BASE + 9)
#define TEST_RULE  "OE_IOM_180_010"
#define TEST_DESC  "HPM support and counter requirements      "

/* Minimum number of event counters required (ME_IOM_200) */
#define MIN_HPM_EVENT_COUNTERS  4

/* Minimum counter width in bits (OE_IOM_210) */
#define MIN_COUNTER_WIDTH       40

/**
 * @brief Verify HPM (Hardware Performance Monitor) capabilities.
 *
 * OE_IOM_180_010: IOMMU SHOULD support HPM (report).
 * ME_IOM_190_010: HPM MUST support cycles counter (iohpmcycles writeable).
 * ME_IOM_200_010: HPM MUST have >= 4 event counters.
 * OE_IOM_210_010: Counters MUST be >= 40 bits wide.
 *
 * For IOMMUs with HPM (caps.HPM=1), verify:
 *   1. iohpmcycles register is writeable
 *   2. At least 4 event counters exist
 *   3. Counter width is >= 40 bits
 */
static
void
payload(void)
{
  uint32_t hart_index = val_hart_get_index_mpid(val_hart_get_mpid());
  uint32_t iommu_num = val_iommu_get_num();
  uint32_t index;
  uint64_t base_addr, reg_cap;
  uint64_t cycles_val, cycles_read;
  uint64_t ctr_val, ctr_read;
  uint32_t num_counters;
  uint32_t ctr_idx;
  uint32_t hpm_found = 0;

  if (iommu_num == 0) {
      val_print(ACS_PRINT_DEBUG, "\n       No IOMMUs found", 0);
      val_set_status(hart_index, RESULT_SKIP(TEST_NUM, 1));
      return;
  }

  for (index = 0; index < iommu_num; index++) {
    if (val_iommu_get_info(index, IOMMU_INFO_TYPE) !=
        EFI_ACPI_6_5_RIMT_DEVICE_TYPE_IOMMU)
        continue;

    base_addr = val_iommu_get_info(index, IOMMU_INFO_BASE_ADDRESS);
    val_memory_map_add_mmio(base_addr, 0x1000);

    reg_cap = val_mmio_read64(base_addr + RISCV_IOMMU_REG_CAP);

    if (!(reg_cap & RISCV_IOMMU_CAP_HPM)) {
        val_print(ACS_PRINT_WARN,
                  "\n       IOMMU %d: HPM not supported (SHOULD)", index);
        continue;
    }

    hpm_found = 1;
    val_print(ACS_PRINT_INFO,
              "\n       IOMMU %d: HPM supported", index);

    /* ME_IOM_190: Verify iohpmcycles is writeable */
    /* First inhibit counting */
    val_mmio_write(base_addr + RISCV_IOMMU_REG_IOCOUNTINH,
                   RISCV_IOMMU_IOCOUNTINH_CY);

    cycles_val = val_mmio_read64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES);
    val_mmio_write64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES, 0x0ULL);
    cycles_read = val_mmio_read64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES);

    if (cycles_read != 0x0ULL) {
        /* Try writing a known pattern */
        val_mmio_write64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES, 0x12345ULL);
        cycles_read = val_mmio_read64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES);
        if (cycles_read == cycles_val) {
            val_print(ACS_PRINT_ERR,
                      "\n       IOMMU %d: iohpmcycles not writeable", index);
            val_set_status(hart_index, RESULT_FAIL(TEST_NUM, 1));
            return;
        }
    }

    /* Restore cycles counter */
    val_mmio_write64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES, cycles_val);

    /* ME_IOM_200: Count available event counters (iohpmctr[1..N]).
     * Try writing to each counter register. If writeable, it exists. */
    num_counters = 0;
    for (ctr_idx = 0; ctr_idx < 31; ctr_idx++) {
        uint64_t ctr_offset = RISCV_IOMMU_REG_IOHPMCTR_BASE +
                              (ctr_idx * 8);
        ctr_val = val_mmio_read64(base_addr + ctr_offset);
        val_mmio_write64(base_addr + ctr_offset, ~ctr_val);
        ctr_read = val_mmio_read64(base_addr + ctr_offset);
        val_mmio_write64(base_addr + ctr_offset, ctr_val);

        if (ctr_read != ctr_val)
            num_counters++;
        else
            break;  /* Counters are contiguous starting from index 1 */
    }

    val_print(ACS_PRINT_INFO,
              "\n       IOMMU %d: %d event counters found", num_counters);

    if (num_counters < MIN_HPM_EVENT_COUNTERS) {
        val_print(ACS_PRINT_ERR,
                  "\n       IOMMU %d: need >= 4 event counters", index);
        val_set_status(hart_index, RESULT_FAIL(TEST_NUM, 2));
        return;
    }

    /* OE_IOM_210: Check counter width >= 40 bits.
     * Write all-1s to iohpmcycles, read back to determine width. */
    val_mmio_write64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES,
                     0xFFFFFFFFFFFFFFFFULL);
    cycles_read = val_mmio_read64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES);
    val_mmio_write64(base_addr + RISCV_IOMMU_REG_IOHPMCYCLES, cycles_val);

    /* Count set bits to determine width (top bit may be overflow flag) */
    if (cycles_read < ((1ULL << MIN_COUNTER_WIDTH) - 1)) {
        val_print(ACS_PRINT_ERR,
                  "\n       IOMMU %d: counter width < 40 bits", index);
        val_set_status(hart_index, RESULT_FAIL(TEST_NUM, 3));
        return;
    }

    val_print(ACS_PRINT_DEBUG,
              "\n       IOMMU %d: counter width OK", index);
  }

  if (!hpm_found) {
      /* HPM is SHOULD - skip if none found */
      val_set_status(hart_index, RESULT_SKIP(TEST_NUM, 2));
      return;
  }

  val_set_status(hart_index, RESULT_PASS(TEST_NUM, 1));
}

uint32_t
os_iom009_entry(uint32_t num_hart)
{
  uint32_t status = ACS_STATUS_FAIL;

  num_hart = 1;

  status = val_initialize_test(TEST_NUM, TEST_DESC, num_hart);
  if (status != ACS_STATUS_SKIP)
      val_run_test_payload(TEST_NUM, num_hart, payload, 0);

  status = val_check_for_error(TEST_NUM, num_hart, TEST_RULE);
  val_report_status(0, BSA_ACS_END(TEST_NUM), NULL);

  return status;
}
