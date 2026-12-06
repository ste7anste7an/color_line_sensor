#include "uart1_driver.h"

/* =========================================================
   LOW LEVEL USART1 DRIVER (PA9/PA10)

   USART1 RX is connected to DMA1 channel 5. The DMA channel
   continuously writes to this circular buffer, so received bytes
   are not lost while NeoPixel output temporarily disables CPU
   interrupts.
   ========================================================= */

#define UART1_RX_DMA_BUF_SIZE 512

static volatile uint8_t uart1_rxbuf[UART1_RX_DMA_BUF_SIZE];
static uint16_t uart1_tail = 0;

static inline uint16_t uart1_dma_head() {
  uint16_t remaining = DMA_GetCurrDataCounter(DMA1_Channel5);
  return (UART1_RX_DMA_BUF_SIZE - remaining) % UART1_RX_DMA_BUF_SIZE;
}

static void uart1_begin_hw(uint32_t baud) {
  GPIO_InitTypeDef gpio;
  USART_InitTypeDef us;
  DMA_InitTypeDef dma;

  RCC_APB2PeriphClockCmd(
    RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO | RCC_APB2Periph_USART1,
    ENABLE);
  RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

  // TX PA9
  gpio.GPIO_Pin = GPIO_Pin_9;
  gpio.GPIO_Speed = GPIO_Speed_50MHz;
  gpio.GPIO_Mode = GPIO_Mode_AF_PP;
  GPIO_Init(GPIOA, &gpio);

  // RX PA10
  gpio.GPIO_Pin = GPIO_Pin_10;
  gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
  GPIO_Init(GPIOA, &gpio);

  USART_StructInit(&us);
  us.USART_BaudRate = baud;
  us.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
  USART_Init(USART1, &us);

  // Arduino Serial maps to this same peripheral on the CH32V203C8. Ensure an
  // old RXNE interrupt configuration cannot compete with DMA for DATAR.
  USART_ITConfig(USART1, USART_IT_RXNE, DISABLE);
  NVIC_DisableIRQ(USART1_IRQn);

  DMA_DeInit(DMA1_Channel5);
  DMA_StructInit(&dma);
  dma.DMA_PeripheralBaseAddr = (uint32_t)&USART1->DATAR;
  dma.DMA_MemoryBaseAddr = (uint32_t)uart1_rxbuf;
  dma.DMA_DIR = DMA_DIR_PeripheralSRC;
  dma.DMA_BufferSize = UART1_RX_DMA_BUF_SIZE;
  dma.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
  dma.DMA_MemoryInc = DMA_MemoryInc_Enable;
  dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
  dma.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte;
  dma.DMA_Mode = DMA_Mode_Circular;
  dma.DMA_Priority = DMA_Priority_High;
  dma.DMA_M2M = DMA_M2M_Disable;
  DMA_Init(DMA1_Channel5, &dma);

  uart1_tail = 0;
  DMA_Cmd(DMA1_Channel5, ENABLE);
  USART_DMACmd(USART1, USART_DMAReq_Rx, ENABLE);

  USART_Cmd(USART1, ENABLE);
}

/* =========================================================
   USART1Stream Implementation
   ========================================================= */

void USART1Stream::begin(uint32_t baud) {
  uart1_begin_hw(baud);
}

int USART1Stream::available() {
  uint16_t head = uart1_dma_head();
  return (UART1_RX_DMA_BUF_SIZE + head - uart1_tail) % UART1_RX_DMA_BUF_SIZE;
}

int USART1Stream::read() {
  if (uart1_dma_head() == uart1_tail) return -1;
  uint8_t c = uart1_rxbuf[uart1_tail];
  uart1_tail = (uart1_tail + 1) % UART1_RX_DMA_BUF_SIZE;
  return c;
}

int USART1Stream::peek() {
  if (uart1_dma_head() == uart1_tail) return -1;
  return uart1_rxbuf[uart1_tail];
}

void USART1Stream::flush() {
  while (USART_GetFlagStatus(USART1, USART_FLAG_TC) == RESET)
    ;
}

size_t USART1Stream::write(uint8_t c) {
  while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
    ;
  USART_SendData(USART1, c);
  return 1;
}

size_t USART1Stream::write(const uint8_t *buf, size_t size) {
  for (size_t i = 0; i < size; i++)
    write(buf[i]);
  return size;
}
