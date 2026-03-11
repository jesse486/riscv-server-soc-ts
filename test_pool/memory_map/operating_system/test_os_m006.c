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

#define TEST_NUM   (ACS_MEMORY_MAP_TEST_BASE + 6)
#define TEST_RULE  "MF_MMS_040_010"
#define TEST_DESC  "Load from unmapped PCIe range returns 1s"

static void *branch_to_test;

static
void
esr(uint64_t interrupt_type, void *context)
{
  uint32_t hart_index;

  hart_index = val_hart_get_index_mpid(val_hart_get_mpid());

  /* Update the ELR to return to test specified address */
  val_hart_update_elr(context, (uint64_t)branch_to_test);

  val_print(ACS_PRINT_DEBUG,
            "\n       Received exception of type: %d", interrupt_type);
  /* Exception is also acceptable per spec (no hang/deadlock) */
  val_set_status(hart_index, RESULT_PASS(TEST_NUM, 2));
}

/**
 * @brief Verify that a load from a RISC-V hart to unmapped PCIe memory ranges
 *        returns all 1s and does not cause abnormal behavior.
 *
 * Algorithm (from spec MMS_040):
 *   1. Read the memory base/limit and prefetchable memory base/limit of the
 *      ranges bridged downstream of a root port R.
 *   2. Change limit to reduce the memory limit range by 1 MiB. Let this
 *      excluded 1 MiB range be E.
 *   3. Perform 1, 2, 4, and 8 byte reads to locations in E and verify that
 *      all 1s is returned.
 *
 * Implementation:
 *   For each root port, read the non-prefetchable memory base/limit. Reduce
 *   the limit by 1 MiB to create an unmapped region. Read from that region
 *   and verify all 1s response (or exception, both acceptable).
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
  uint32_t np_base, np_limit;
  uint32_t original_np_mem;
  uint32_t new_limit;
  uint64_t test_addr;
  uint32_t found_rp = 0;
  uint32_t status;
  volatile uint8_t  data8;
  volatile uint16_t data16;
  volatile uint32_t data32;
  volatile uint64_t data64;

  index = val_hart_get_index_mpid(val_hart_get_mpid());

  /* Install exception handlers */
  status = val_hart_install_esr(EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS, esr);
  status |= val_hart_install_esr(EXCEPT_AARCH64_SERROR, esr);
  if (status) {
      val_print(ACS_PRINT_ERR,
                "\n       Failed to install exception handler", 0);
      val_set_status(index, RESULT_FAIL(TEST_NUM, 0));
      return;
  }

  num_ecam = val_pcie_get_info(PCIE_INFO_NUM_ECAM, 0);
  if (num_ecam == 0) {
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

              status = val_pcie_read_cfg(bdf, TYPE01_VIDR, &reg_value);
              if (status == PCIE_NO_MAPPING || reg_value == PCIE_UNKNOWN_RESPONSE)
                  continue;

              dp_type = val_pcie_device_port_type(bdf);
              if (dp_type != RP)
                  continue;

              /* Read non-prefetchable memory base/limit */
              val_pcie_read_cfg(bdf, TYPE1_NP_MEM, &np_mem_reg);
              original_np_mem = np_mem_reg;

              np_base  = (np_mem_reg & 0xFFF0) << 16;
              np_limit = (np_mem_reg & 0xFFF00000) | 0xFFFFF;

              /* Need at least 2 MiB range to shrink by 1 MiB */
              if (np_limit < np_base + 0x200000 || np_mem_reg == 0)
                  continue;

              found_rp = 1;

              /* Reduce the limit by 1 MiB to create unmapped region E */
              new_limit = ((np_limit - 0x100000) & 0xFFF00000);
              val_pcie_write_cfg(bdf, TYPE1_NP_MEM,
                                (np_mem_reg & 0x0000FFFF) | new_limit);

              /* The excluded range E starts at new_limit + 0x100000 */
              test_addr = (uint64_t)(new_limit + 0x100000);

              val_print(ACS_PRINT_DEBUG,
                        "\n       Testing unmapped range at 0x%llx", test_addr);

              branch_to_test = &&restore_and_next;

              /* 1-byte read */
              data8 = *((volatile uint8_t *)test_addr);
              if (data8 != 0xFF) {
                  val_print(ACS_PRINT_ERR,
                            "\n       1-byte read: expected 0xFF, got 0x%x", data8);
                  val_pcie_write_cfg(bdf, TYPE1_NP_MEM, original_np_mem);
                  val_set_status(index, RESULT_FAIL(TEST_NUM, 1));
                  return;
              }

              /* 2-byte read */
              data16 = *((volatile uint16_t *)test_addr);
              if (data16 != 0xFFFF) {
                  val_print(ACS_PRINT_ERR,
                            "\n       2-byte read: expected 0xFFFF, got 0x%x", data16);
                  val_pcie_write_cfg(bdf, TYPE1_NP_MEM, original_np_mem);
                  val_set_status(index, RESULT_FAIL(TEST_NUM, 2));
                  return;
              }

              /* 4-byte read */
              data32 = *((volatile uint32_t *)test_addr);
              if (data32 != 0xFFFFFFFF) {
                  val_print(ACS_PRINT_ERR,
                            "\n       4-byte read: expected 0xFFFFFFFF, got 0x%x", data32);
                  val_pcie_write_cfg(bdf, TYPE1_NP_MEM, original_np_mem);
                  val_set_status(index, RESULT_FAIL(TEST_NUM, 3));
                  return;
              }

              /* 8-byte read */
              data64 = *((volatile uint64_t *)test_addr);
              if (data64 != 0xFFFFFFFFFFFFFFFFULL) {
                  val_print(ACS_PRINT_ERR,
                            "\n       8-byte read: expected all 1s, got 0x%llx", data64);
                  val_pcie_write_cfg(bdf, TYPE1_NP_MEM, original_np_mem);
                  val_set_status(index, RESULT_FAIL(TEST_NUM, 4));
                  return;
              }

restore_and_next:
              val_pcie_write_cfg(bdf, TYPE1_NP_MEM, original_np_mem);

              /* If we got here without failing, pass for this RP */
              if (!IS_TEST_PASS(val_get_status(index)))
                  val_set_status(index, RESULT_PASS(TEST_NUM, 1));
              return;  /* Test one RP is sufficient */
          }
        }
      }
  }

  if (!found_rp) {
      val_print(ACS_PRINT_DEBUG,
                "\n       No suitable root port found for testing", 0);
      val_set_status(index, RESULT_SKIP(TEST_NUM, 2));
  }
}

uint32_t
os_m006_entry(uint32_t num_hart)
{

  uint32_t status = ACS_STATUS_FAIL;

  num_hart = 1;  /* This test is run on single processor */

  status = val_initialize_test(TEST_NUM, TEST_DESC, num_hart);
  if (status != ACS_STATUS_SKIP)
      val_run_test_payload(TEST_NUM, num_hart, payload, 0);

  status = val_check_for_error(TEST_NUM, num_hart, TEST_RULE);

  val_report_status(0, BSA_ACS_END(TEST_NUM), NULL);

  return status;
}
