#include "spi.h"


inline int spidev_sync(struct spi_context *spicontext, struct spi_message *message)
{
	int status;
	struct spi_device *spi;

	mutex_lock(&spicontext->spi_lock);
	spi = spicontext->spi;
	mutex_unlock(&spicontext->spi_lock);

	if (spi == NULL)
		status = -ESHUTDOWN;
	else
		status = spi_sync(spi, message);

	if (status == 0)
		status = message->actual_length;

	return status;
}

inline int spidev_sync_write(struct spi_context *spicontext, u8 adr, u8 *buf, size_t len)
{
	struct spi_transfer	*trf;
	struct spi_message	msg;
	u8 *tx_data;
	int ret = -EINVAL;

	if(!buf || !len) return -EINVAL;

	trf = kzalloc(sizeof(struct spi_transfer), GFP_KERNEL);
	if (!trf) return -ENOMEM;

	tx_data = kmalloc(sizeof(char)+ len, GFP_KERNEL);
	if (!tx_data) goto free_trf;

	*tx_data = RC522_ADDR_W(adr);
	memcpy(tx_data + 1, buf, len);

	trf->tx_buf = tx_data;
	trf->len = len + 1;

	spi_message_init(&msg);
	spi_message_add_tail(trf, &msg);
	ret = spidev_sync(spicontext, &msg);

	kfree(tx_data);
free_trf:
	kfree(trf);
	return ret;
}

inline int spidev_sync_read(struct spi_context *spicontext, u8 adr, u8 *buf, size_t len)
{
	struct spi_transfer	*trf;
	struct spi_message	msg;
	u8 *rx_data;
	u8 tx_data;
	int ret = -EINVAL;

	if(!buf || !len) return -EINVAL;

	trf = kzalloc(sizeof(struct spi_transfer) * 2, GFP_KERNEL);
	if (!trf) return -ENOMEM;

	tx_data = RC522_ADDR_R(adr);

	rx_data = kmalloc(len, GFP_KERNEL);
	if (!rx_data) goto free_trf;

	trf[0].tx_buf = &tx_data;
	trf[0].len = 1;
	trf[1].rx_buf = rx_data;
	trf[1].len = len;

	spi_message_init_with_transfers(&msg, trf, 2);

	ret = spidev_sync(spicontext, &msg);

	if (ret < 0) goto free_rx;

	memcpy(buf, rx_data, len);

free_rx:
	kfree(rx_data);
free_trf:
	kfree(trf);
	return ret;
}

inline int spidev_write_u8(struct spi_context *spicontext, u8 adr, u8 reg)
{
	u8 buf = reg;
	return spidev_sync_write(spicontext, adr, &buf, 1);
}

inline int spidev_read_u8(struct spi_context *spicontext, u8 adr, u8 *buf)
{
	return spidev_sync_read(spicontext, adr, buf, 1);
}

inline int spidev_set_bit_mask(struct spi_context *spicontext, u8 adr, u8 mask)
{
	u8 reg;
	int ret;
	ret = spidev_read_u8(spicontext, adr, &reg);
	if (ret < 0) return ret;
	reg |= mask;
	ret = spidev_write_u8(spicontext, adr, reg);

	return ret;
}

inline int spidev_clear_bit_mask(struct spi_context *spicontext, u8 adr, u8 mask)
{
	u8 reg = 0;
	int ret;
	ret = spidev_read_u8(spicontext, adr, &reg);
	if (ret < 0) return ret;
	reg &= ~mask;
	ret = spidev_write_u8(spicontext, adr, reg);

	return ret;
}
