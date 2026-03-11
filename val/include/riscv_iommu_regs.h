#ifndef __RISCV_IOMMU_REGS_H__
#define __RISCV_IOMMU_REGS_H__

/*
 * RISC-V IOMMU Register Definitions
 * Based on RISC-V IOMMU Specification v1.0
 * Reference: QEMU hw/riscv/riscv-iommu-bits.h
 */

/* 5.3 Capabilities Register (64-bit, offset 0x0000) */
#define RISCV_IOMMU_REG_CAP             0x0000
#define RISCV_IOMMU_CAP_VERSION_MSK     0xFFULL
#define RISCV_IOMMU_CAP_VERSION_1_0     0x10ULL
#define RISCV_IOMMU_CAP_SV32            (1ULL << 8)
#define RISCV_IOMMU_CAP_SV39            (1ULL << 9)
#define RISCV_IOMMU_CAP_SV48            (1ULL << 10)
#define RISCV_IOMMU_CAP_SV57            (1ULL << 11)
#define RISCV_IOMMU_CAP_SV32X4          (1ULL << 16)
#define RISCV_IOMMU_CAP_SV39X4          (1ULL << 17)
#define RISCV_IOMMU_CAP_SV48X4          (1ULL << 18)
#define RISCV_IOMMU_CAP_SV57X4          (1ULL << 19)
#define RISCV_IOMMU_CAP_AMO_MRIF        (1ULL << 20)
#define RISCV_IOMMU_CAP_MSI_FLAT        (1ULL << 22)
#define RISCV_IOMMU_CAP_MSI_MRIF        (1ULL << 23)
#define RISCV_IOMMU_CAP_ATS             (1ULL << 25)
#define RISCV_IOMMU_CAP_T2GPA           (1ULL << 26)
#define RISCV_IOMMU_CAP_END             (1ULL << 27)
#define RISCV_IOMMU_CAP_IGS_MSK         (3ULL << 28)
#define RISCV_IOMMU_CAP_IGS_SHIFT       28
#define RISCV_IOMMU_CAP_HPM             (1ULL << 30)
#define RISCV_IOMMU_CAP_DBG             (1ULL << 31)
#define RISCV_IOMMU_CAP_PAS_MSK         (0x3FULL << 32)
#define RISCV_IOMMU_CAP_PAS_SHIFT       32
#define RISCV_IOMMU_CAP_PD8             (1ULL << 38)
#define RISCV_IOMMU_CAP_PD17            (1ULL << 39)
#define RISCV_IOMMU_CAP_PD20            (1ULL << 40)

/* IGS field values */
#define RISCV_IOMMU_IGS_MSI_ONLY        0
#define RISCV_IOMMU_IGS_WSI_ONLY        1
#define RISCV_IOMMU_IGS_BOTH            2

/* 5.4 Features Control Register (32-bit, offset 0x0008) */
#define RISCV_IOMMU_REG_FCTL            0x0008
#define RISCV_IOMMU_FCTL_BE             (1U << 0)
#define RISCV_IOMMU_FCTL_WSI            (1U << 1)

/* HPM Registers */
#define RISCV_IOMMU_REG_IOCOUNTOVF      0x0058
#define RISCV_IOMMU_REG_IOCOUNTINH      0x005C
#define RISCV_IOMMU_REG_IOHPMCYCLES     0x0068
#define RISCV_IOMMU_REG_IOHPMCTR_BASE   0x0070  /* iohpmctr[1] */
#define RISCV_IOMMU_REG_IOHPMEVT_BASE   0x0160  /* iohpmevt[1] */
#define RISCV_IOMMU_IOCOUNTOVF_CY       (1U << 0)
#define RISCV_IOMMU_IOCOUNTINH_CY       (1U << 0)

#endif /* __RISCV_IOMMU_REGS_H__ */
