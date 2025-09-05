################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_f32.c \
../Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_init_f32.c \
../Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_f32.c 

OBJS += \
./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_f32.o \
./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_init_f32.o \
./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_f32.o 

C_DEPS += \
./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_f32.d \
./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_init_f32.d \
./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_f32.d 


# Each subdirectory must supply rules for building sources it contributes
Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/%.o Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/%.su Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/%.cyclo: ../Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/%.c Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DARM_MATH_CM4 -DUSE_HAL_DRIVER -DSTM32F401xE -c -I"C:/Users/ChoiSeongHyeon/Desktop/SR_CODE/RTOS-Machine-Fault-Diagnosis-feature-usb/RTOS-Machine-Fault-Diagnosis-feature-multi_task/Core/Inc" -I"C:/Users/ChoiSeongHyeon/Desktop/SR_CODE/RTOS-Machine-Fault-Diagnosis-feature-usb/RTOS-Machine-Fault-Diagnosis-feature-multi_task/Middlewares/USB_Host_Library" -I"C:/Users/ChoiSeongHyeon/Desktop/SR_CODE/RTOS-Machine-Fault-Diagnosis-feature-usb/RTOS-Machine-Fault-Diagnosis-feature-multi_task/Core/Inc/FreeRTOS" -I"C:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/STM32F4xx_HAL_Driver/Inc" -I"C:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/STM32F4xx_HAL_Driver/Inc/Legacy" -I"C:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"C:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/CMSIS/Include" -I"C:/Users/ChoiSeongHyeon/Desktop/SR_CODE/RTOS-Machine-Fault-Diagnosis-feature-usb/RTOS-Machine-Fault-Diagnosis-feature-multi_task/Core/Inc/FreeRTOS/port" -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/STM32F4xx_HAL_Driver/Inc -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/STM32F4xx_HAL_Driver/Inc/Legacy -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/CMSIS/Device/ST/STM32F4xx/Include -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/CMSIS/Include -I"C:/Users/ChoiSeongHyeon/Desktop/SR_CODE/RTOS-Machine-Fault-Diagnosis-feature-usb/RTOS-Machine-Fault-Diagnosis-feature-multi_task/USB_HOST/App" -I"C:/Users/ChoiSeongHyeon/Desktop/SR_CODE/RTOS-Machine-Fault-Diagnosis-feature-usb/RTOS-Machine-Fault-Diagnosis-feature-multi_task/USB_HOST/Target" -I"C:/Users/ChoiSeongHyeon/Desktop/SR_CODE/RTOS-Machine-Fault-Diagnosis-feature-usb/RTOS-Machine-Fault-Diagnosis-feature-multi_task/Middlewares/ARM/CMSIS/DSP/Include" -I"C:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Middlewares/ST/STM32_USB_Host_Library/Core/Inc" -I"C:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Middlewares/ST/STM32_USB_Host_Library/Class/AUDIO/Inc" -I../Core/Inc -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/STM32F4xx_HAL_Driver/Inc -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/STM32F4xx_HAL_Driver/Inc/Legacy -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/CMSIS/Device/ST/STM32F4xx/Include -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Drivers/CMSIS/Include -I../USB_HOST/App -I../USB_HOST/Target -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Middlewares/ST/STM32_USB_Host_Library/Core/Inc -IC:/Users/ChoiSeongHyeon/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.2/Middlewares/ST/STM32_USB_Host_Library/Class/AUDIO/Inc -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-Middlewares-2f-ARM-2f-CMSIS-2f-DSP-2f-Source-2f-FilteringFunctions

clean-Middlewares-2f-ARM-2f-CMSIS-2f-DSP-2f-Source-2f-FilteringFunctions:
	-$(RM) ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_f32.cyclo ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_f32.d ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_f32.o ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_f32.su ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_init_f32.cyclo ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_init_f32.d ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_init_f32.o ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_decimate_init_f32.su ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_f32.cyclo ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_f32.d ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_f32.o ./Middlewares/ARM/CMSIS/DSP/Source/FilteringFunctions/arm_fir_f32.su

.PHONY: clean-Middlewares-2f-ARM-2f-CMSIS-2f-DSP-2f-Source-2f-FilteringFunctions

