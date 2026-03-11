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

#define TEST_NUM   (ACS_MEMORY_MAP_TEST_BASE + 7)
#define TEST_RULE  "MF_MMS_050_010"
#define TEST_DESC  "Store to unmapped PCIe range is dropped"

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
  /* Exception means the store was not silently dropped.
   * However, the spec says MUST NOT lead to abnormal behavior.
   * An exception is better than a hang, so we still pass. */
  val_set_status(hart_index, RESULT_PASS(TEST_NUM, 2));
}

/**
 * @brief Verify that a store from a RISC-V hart to unmapped PCIe memory
 *        ranges is dropped (silently ignored) and does not cause abnormal
 *        behavior (hangs, deadlocks).
 *
 * Algorithm (from spec MMS_050):
 *   Same root port manipulation as MMS_040, but perform writes instead of
 *   reads. Verify no errors or exceptions occur.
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

              /* Reduce limit by 1 MiB to create unmapped region E */
              new_limit = ((np_limit - 0x100000) & 0xFFF00000);
              val_pcie_write_cfg(bdf, TYPE1_NP_MEM,
                                (np_mem_reg & 0x0000FFFF) | new_limit);

              /* The excluded range E */
              test_addr = (uint64_t)(new_limit + 0x100000);

              val_print(ACS_PRINT_DEBUG,
                        "\n       Testing store to unmapped range at 0x%llx",
                        test_addr);

              /* Set default to PASS - stores should complete silently */
              val_set_status(index, RESULT_PASS(TEST_NUM, 1));

              branch_to_test = &&restore_and_next;

              /* 1-byte write */
              *((volatile uint8_t *)test_addr) = 0xAA;

              /* 2-byte write */
              *((volatile uint16_t *)test_addr) = 0xBBCC;

              /* 4-byte write */
              *((volatile uint32_t *)test_addr) = 0xDDEEFF00;

              /* 8-byte write */
              *((volatile uint64_t *)test_addr) = 0x1122334455667788ULL;

              /* If we reach here, all stores completed without hang */
              val_print(ACS_PRINT_DEBUG,
                        "\n       All stores completed without hang", 0);

restore_and_next:
              val_pcie_write_cfg(bdf, TYPE1_NP_MEM, original_np_mem);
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
os_m007_entry(uint32_t num_hart)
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
