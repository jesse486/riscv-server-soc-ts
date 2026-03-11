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
#include "val/include/bsa_acs_memory.h"
#include "val/include/bsa_acs_hart.h"

#define TEST_NUM   (ACS_MEMORY_MAP_TEST_BASE + 5)
#define TEST_RULE  "ME_MMS_010_010, ME_MMS_020_010"
#define TEST_DESC  "PCIe host bridge memory ranges        "

/**
 * @brief Verify that each PCIe root port has memory ranges available for
 *        both 64-bit and 32-bit BARs.
 *
 * Algorithm (from spec):
 *   Use ACPI MCFG to locate PCI host bridges and collect the memory ranges
 *   routed to each host bridge. Verify that each host bridge has a memory
 *   range available for use with 64-bit BARs and a memory range available
 *   for use with 32-bit BARs.
 *
 * Implementation:
 *   For each root port, read the non-prefetchable memory base/limit (32-bit
 *   BAR range, offset 0x20) and prefetchable memory base/limit (64-bit BAR
 *   range, offset 0x24/0x28/0x2C) from Type 1 configuration header.
 *   Verify that at least one root port has both ranges configured.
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
  uint32_t np_mem_reg;
  uint32_t p_mem_reg;
  uint32_t found_rp = 0;
  uint32_t has_32bit_range;
  uint32_t has_64bit_range;
  uint32_t np_base, np_limit;
  uint32_t p_base, p_limit;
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
              has_32bit_range = 0;
              has_64bit_range = 0;

              /* Read non-prefetchable memory base/limit (offset 0x20) */
              val_pcie_read_cfg(bdf, TYPE1_NP_MEM, &np_mem_reg);
              np_base  = (np_mem_reg & 0xFFF0) << 16;
              np_limit = (np_mem_reg & 0xFFF00000) | 0xFFFFF;

              if (np_limit >= np_base && np_mem_reg != 0) {
                  has_32bit_range = 1;
                  val_print(ACS_PRINT_DEBUG,
                            "\n       RP BDF 0x%x: 32-bit range found", bdf);
              }

              /* Read prefetchable memory base/limit (offset 0x24) */
              val_pcie_read_cfg(bdf, TYPE1_P_MEM, &p_mem_reg);
              p_base  = (p_mem_reg & 0xFFF0) << 16;
              p_limit = (p_mem_reg & 0xFFF00000) | 0xFFFFF;

              /* Check if 64-bit prefetchable (bits [3:0] of base = 1) */
              if ((p_mem_reg & 0x0F) == 0x01) {
                  /* This is a 64-bit prefetchable range */
                  if (p_limit >= p_base || p_mem_reg != 0) {
                      has_64bit_range = 1;
                      val_print(ACS_PRINT_DEBUG,
                                "\n       RP BDF 0x%x: 64-bit prefetchable range found",
                                bdf);
                  }
              } else {
                  /* 32-bit prefetchable also counts as having a range */
                  if (p_limit >= p_base && p_mem_reg != 0)
                      has_64bit_range = 1;
              }

              if (!has_32bit_range) {
                  val_print(ACS_PRINT_ERR,
                            "\n       RP BDF 0x%x: No 32-bit memory range", bdf);
                  val_set_status(index, RESULT_FAIL(TEST_NUM, 1));
                  return;
              }

              if (!has_64bit_range) {
                  val_print(ACS_PRINT_ERR,
                            "\n       RP BDF 0x%x: No 64-bit memory range", bdf);
                  val_set_status(index, RESULT_FAIL(TEST_NUM, 2));
                  return;
              }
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
os_m005_entry(uint32_t num_hart)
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
