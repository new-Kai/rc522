#ifndef _SPI_H_
#define _SPI_H_
 
#include <linux/spi/spi.h>

/**
 * @brief 寄存器地址
 * bit7    | bit6 … bit1       | bit0
 * MSB（R） | 寄存器地址 (6 位) | 保留 / 必须为 0
 */
#define RC522_ADDR_R(a)   (0x80 | (((a) << 1) & 0x7E))

/**
 * @brief 寄存器地址
 * bit7    | bit6 … bit1       | bit0
 * MSB（W） | 寄存器地址 (6 位) | 保留 / 必须为 0
 */
#define RC522_ADDR_W(a)   ((((a) << 1) & 0x7E) & ~0x80)

struct spi_context {
    struct spi_device *spi;
	struct mutex spi_lock;
    u32 speed_hz;
};

inline int spidev_sync(struct spi_context *spicontext, struct spi_message *message);

inline int spidev_sync_write(struct spi_context *spicontext, u8 adr, u8 *buf, size_t len);
inline int spidev_sync_read(struct spi_context *spicontext, u8 adr, u8 *buf, size_t len);

inline int spidev_write_u8(struct spi_context *spicontext, u8 adr, u8 reg);
inline int spidev_read_u8(struct spi_context *spicontext, u8 adr, u8 *buf);

inline int spidev_set_bit_mask(struct spi_context *spicontext, u8 adr, u8 mask);
inline int spidev_clear_bit_mask(struct spi_context *spicontext, u8 adr, u8 mask);


#endif