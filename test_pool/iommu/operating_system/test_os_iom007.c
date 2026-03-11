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

#define TEST_NUM   (ACS_IOMMU_TEST_NUM_BASE + 7)
#define TEST_RULE  "ME_IOM_140_010"
#define TEST_DESC  "IOMMU supports little-endian access       "

/**
 * @brief Verify IOMMU supports little-endian register access.
 *
 * ME_IOM_140: IOMMU MUST support little-endian.
 * OE_IOM_150: IOMMU MAY support big-endian.
 *
 * Check fctl.BE: If it reads as 0 and stays 0 after write-1,
 * only little-endian is supported (MUST pass).
 * If it can be set to 1, big-endian is also supported (report).
 */
static
void
payload(void)
{
  uint32_t hart_index = val_hart_get_index_mpid(val_hart_get_mpid());
  uint32_t iommu_num = val_iommu_get_num();
  uint32_t index;
  uint64_t base_addr;
  uint32_t fctl, fctl_new;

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

    fctl = val_mmio_read(base_addr + RISCV_IOMMU_REG_FCTL);
    val_print(ACS_PRINT_DEBUG,
              "\n       IOMMU %d fctl: 0x%x", index);

    /* fctl.BE must be 0 in little-endian mode (current access mode) */
    if (fctl & RISCV_IOMMU_FCTL_BE) {
        val_print(ACS_PRINT_ERR,
                  "\n       IOMMU %d: fctl.BE=1 unexpectedly", index);
        val_set_status(hart_index, RESULT_FAIL(TEST_NUM, 1));
        return;
    }

    /* Try to set BE bit to check if big-endian is supported (OE_IOM_150) */
    val_mmio_write(base_addr + RISCV_IOMMU_REG_FCTL,
                   fctl | RISCV_IOMMU_FCTL_BE);
    fctl_new = val_mmio_read(base_addr + RISCV_IOMMU_REG_FCTL);

    if (fctl_new & RISCV_IOMMU_FCTL_BE) {
        val_print(ACS_PRINT_INFO,
                  "\n       IOMMU %d also supports big-endian", index);
        /* Restore to little-endian */
        val_mmio_write(base_addr + RISCV_IOMMU_REG_FCTL, fctl);
    } else {
        val_print(ACS_PRINT_DEBUG,
                  "\n       IOMMU %d: little-endian only", index);
    }
  }

  val_set_status(hart_index, RESULT_PASS(TEST_NUM, 1));
}

uint32_t
os_iom007_entry(uint32_t num_hart)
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
