microblaze_ss = ss.source_set()
microblaze_ss.add(files('boot.c'))
microblaze_ss.add(when: 'CONFIG_PETALOGIX_S3ADSP1800', if_true: files('petalogix_s3adsp1800_mmu.c'))
microblaze_ss.add(when: 'CONFIG_PETALOGIX_ML605', if_true: files('petalogix_ml605_mmu.c'))
microblaze_ss.add(when: 'CONFIG_XLNX_ZYNQMP_PMU', if_true: files('xlnx-zynqmp-pmu.c'))

microblaze_ss.add(when: 'CONFIG_NEXYS4DDR_GYRO_RACER', if_true: files('gyro_racer.c', 'gyro_video.c', 'gyro_audio.c', 'gyro_input.c'))

hw_arch += {'microblaze': microblaze_ss}
