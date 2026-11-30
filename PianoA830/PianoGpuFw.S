.section .rdata,"dr"
.balign 16
.globl native_adreno_firmware_image
native_adreno_firmware_image:
    .incbin "fw/gen80000_gmu.bin"
native_adreno_firmware_image_end:

.balign 16
.globl native_adreno_sqe_firmware_image
native_adreno_sqe_firmware_image:
    .incbin "fw/gen80000_sqe.fw"
native_adreno_sqe_firmware_image_end:

.balign 16
.globl native_adreno_aqe_firmware_image
native_adreno_aqe_firmware_image:
    .incbin "fw/gen80000_aqe.fw"
native_adreno_aqe_firmware_image_end:

.balign 16
.globl native_adreno_zap_image
native_adreno_zap_image:
    .incbin "fw/gen80000_zap.mbn"
native_adreno_zap_image_end:

.balign 8
.globl native_adreno_firmware_image_size
native_adreno_firmware_image_size:
    .quad native_adreno_firmware_image_end - native_adreno_firmware_image

.globl native_adreno_sqe_firmware_image_size
native_adreno_sqe_firmware_image_size:
    .quad native_adreno_sqe_firmware_image_end - native_adreno_sqe_firmware_image

.globl native_adreno_aqe_firmware_image_size
native_adreno_aqe_firmware_image_size:
    .quad native_adreno_aqe_firmware_image_end - native_adreno_aqe_firmware_image

.globl native_adreno_zap_image_size
native_adreno_zap_image_size:
    .quad native_adreno_zap_image_end - native_adreno_zap_image
