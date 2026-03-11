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

#define TEST_NUM   (ACS_IOMMU_TEST_NUM_BASE + 5)
#define TEST_RULE  "OE_IOM_090_010"
#define TEST_DESC  "Report ATS and T2GPA support              "

/**
 * @brief Report IOMMU ATS and T2GPA capabilities.
 *
 * OE_IOM_090_010: PCIe RP SHOULD support ATS.
 * OE_IOM_100_010: PCIe RP SHOULD support T2GPA with ATS.
 * OE_IOM_120_010: RCiEP MAY support T2GPA with ATS.
 *
 * These are observational/SHOULD/MAY requirements.
 */
static
void
payload(void)
{
  uint32_t hart_index = val_hart_get_index_mpid(val_hart_get_mpid());
  uint32_t iommu_num = val_iommu_get_num();
  uint32_t index;
  uint64_t base_addr, reg_cap;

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

    if (reg_cap & RISCV_IOMMU_CAP_ATS)
        val_print(ACS_PRINT_INFO,
                  "\n       IOMMU %d supports ATS", index);
    else
        val_print(ACS_PRINT_WARN,
                  "\n       IOMMU %d lacks ATS (SHOULD for PCIe RP)", index);

    if (reg_cap & RISCV_IOMMU_CAP_T2GPA)
        val_print(ACS_PRINT_INFO,
                  "\n       IOMMU %d supports T2GPA", index);
    else
        val_print(ACS_PRINT_WARN,
                  "\n       IOMMU %d lacks T2GPA (SHOULD with ATS)", index);
  }

  /* SHOULD/MAY requirements - always pass but report findings */
  val_set_status(hart_index, RESULT_PASS(TEST_NUM, 1));
}

uint32_t
os_iom005_entry(uint32_t num_hart)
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
