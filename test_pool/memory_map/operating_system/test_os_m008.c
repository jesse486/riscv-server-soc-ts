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

#include "val/include/bsa_acs_pcie.h"
#include "val/include/bsa_acs_hart.h"

#define TEST_NUM   (ACS_MEMORY_MAP_TEST_BASE + 8)
#define TEST_RULE  "ME_MMS_080_010"
#define TEST_DESC  "Root port must not have EA capability  "

/**
 * @brief Verify that no PCIe root port reports the Enhanced Allocation (EA)
 *        capability.
 *
 * Algorithm (from spec MMS_080):
 *   For each PCIe root port, verify that no EA capability is reported.
 *
 * Rationale (from spec):
 *   SoC MUST NOT use EA capability to indicate memory resources for
 *   allocation to endpoints downstream of a PCIe root port.
 */
static
void
payload(void)
{
  uint32_t num_ecam;
  uint32_t index;
  uint32_t bdf;
  uint32_t bus, end_bus, segment;
  uint32_t bus_index, dev_index, func_index;
  uint32_t reg_value;
  uint32_t dp_type;
  uint32_t ea_offset;
  uint32_t found_rp = 0;
  uint32_t status;

  index = val_hart_get_index_mpid(val_hart_get_mpid());

  num_ecam = val_pcie_get_info(PCIE_INFO_NUM_ECAM, 0);
  if (num_ecam == 0) {
      val_print(ACS_PRINT_ERR, "\n       No ECAM region found", 0);
      val_set_status(index, RESULT_SKIP(TEST_NUM, 1));
      return;
  }

  while (num_ecam) {
      num_ecam--;
      segment = val_pcie_get_info(PCIE_INFO_SEGMENT, num_ecam);
      bus = val_pcie_get_info(PCIE_INFO_START_BUS, num_ecam);
      end_bus = val_pcie_get_info(PCIE_INFO_END_BUS, num_ecam);

      for (bus_index = bus; bus_index <= end_bus; bus_index++) {
        for (dev_index = 0; dev_index < PCIE_MAX_DEV; dev_index++) {
          for (func_index = 0; func_index < PCIE_MAX_FUNC; func_index++) {

              bdf = PCIE_CREATE_BDF(segment, bus_index, dev_index, func_index);

              /* Read Vendor ID to check if function exists */
              status = val_pcie_read_cfg(bdf, TYPE01_VIDR, &reg_value);
              if (status == PCIE_NO_MAPPING || reg_value == PCIE_UNKNOWN_RESPONSE)
                  continue;

              /* Check if this is a root port */
              dp_type = val_pcie_device_port_type(bdf);
              if (dp_type != RP)
                  continue;

              found_rp = 1;

              /* Search for EA capability (CID = 0x14) in PCI capability list */
              status = val_pcie_find_capability(bdf, PCIE_CAP, CID_EA,
                                                &ea_offset);
              if (status == PCIE_SUCCESS) {
                  val_print(ACS_PRINT_ERR,
                            "\n       RP BDF 0x%x has EA capability", bdf);
                  val_set_status(index, RESULT_FAIL(TEST_NUM, 1));
                  return;
              }

              val_print(ACS_PRINT_DEBUG,
                        "\n       RP BDF 0x%x: No EA capability (OK)", bdf);
          }
        }
      }
  }

  if (!found_rp) {
      val_print(ACS_PRINT_DEBUG, "\n       No root ports found", 0);
      val_set_status(index, RESULT_SKIP(TEST_NUM, 2));
      return;
  }

  val_set_status(index, RESULT_PASS(TEST_NUM, 1));
}

uint32_t
os_m008_entry(uint32_t num_hart)
{

  uint32_t status = ACS_STATUS_FAIL;

  num_hart = 1;  /* This test is run on single processor */

  status = val_initialize_test(TEST_NUM, TEST_DESC, num_hart);
  if (status != ACS_STATUS_SKIP)
      val_run_test_payload(TEST_NUM, num_hart, payload, 0);

  /* get the result from all HART and check for failure */
  status = val_check_for_error(TEST_NUM, num_hart, TEST_RULE);

  val_report_status(0, BSA_ACS_END(TEST_NUM), NULL);

  return status;
}
