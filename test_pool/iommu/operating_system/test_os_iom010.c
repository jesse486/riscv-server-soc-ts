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

#define TEST_NUM   (ACS_IOMMU_TEST_NUM_BASE + 10)
#define TEST_RULE  "ME_IOM_220_010"
#define TEST_DESC  "IOMMU DBG capability check                "

/**
 * @brief Verify IOMMU debug register support.
 *
 * ME_IOM_220: IOMMU SHOULD support debug (caps.DBG).
 * Also check that caps.PAS (physical address size) is adequate.
 *
 * For caps.PAS: The value indicates the number of physical address
 * bits supported by the IOMMU. It must be >= the hart's physical
 * address width for proper address translation.
 */
static
void
payload(void)
{
  uint32_t hart_index = val_hart_get_index_mpid(val_hart_get_mpid());
  uint32_t iommu_num = val_iommu_get_num();
  uint32_t index;
  uint64_t base_addr, reg_cap;
  uint64_t pas;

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

    /* Report DBG support (ME_IOM_220 - SHOULD) */
    if (reg_cap & RISCV_IOMMU_CAP_DBG)
        val_print(ACS_PRINT_INFO,
                  "\n       IOMMU %d supports debug (DBG)", index);
    else
        val_print(ACS_PRINT_WARN,
                  "\n       IOMMU %d lacks debug support (SHOULD)", index);

    /* Check PAS field - physical address size */
    pas = (reg_cap & RISCV_IOMMU_CAP_PAS_MSK) >> RISCV_IOMMU_CAP_PAS_SHIFT;
    val_print(ACS_PRINT_INFO,
              "\n       IOMMU %d PAS (PA bits): %d", pas);

    /* For RV64 with Sv48, minimum PA width is typically 44 bits.
     * For Sv39, it's 34 bits. A PAS of 0 means not reported. */
    if (pas > 0 && pas < 34) {
        val_print(ACS_PRINT_ERR,
                  "\n       IOMMU %d: PAS too small (%d bits)", index);
        val_set_status(hart_index, RESULT_FAIL(TEST_NUM, 1));
        return;
    }
  }

  val_set_status(hart_index, RESULT_PASS(TEST_NUM, 1));
}

uint32_t
os_iom010_entry(uint32_t num_hart)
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
