// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/spi/spi.h>
#include <linux/gpio/consumer.h>
#include <linux/pinctrl/consumer.h>
#include <linux/delay.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/atomic.h>
#include <linux/wait.h>
#include <linux/poll.h>
#include "rc522_dev.h"

#define RC522_NAME            "rc522"
#define RC522_MAX_HZ          10000000u       /* 先保守 5MHz（稳定后可提到 8~10MHz） */
#define RC522_SPI_MODE        SPI_MODE_0     /* CPOL=0, CPHA=0 */
#define RC522_SCAN_INTERVAL 	2000

#define RC522_IOC_MAGIC        'R'

/* 基本控制：启动/停止扫描（无参数） */
#define RC522_IOCTL_STOP_SCAN  _IO (RC522_IOC_MAGIC, 0x10)
#define RC522_IOCTL_START_SCAN _IO (RC522_IOC_MAGIC, 0x11)

static struct card_ops m1_ops = {
	.pre_read = m1_pre_read,
	.pre_write = m1_pre_write,
	.read = m1_read,
	.write = m1_write,
};
static struct card_ops nta_ops = {
	.pre_read = nta_pre_read,
	.pre_write = nta_pre_write,
	.read = nta_read,
	.write = nta_write,
};

static int rc522_drv_open(struct inode *inode, struct file *filp)
{
    rc522 *rcdev = container_of(filp->private_data, rc522, miscdev);
	filp->private_data = rcdev;
	mutex_lock(&rcdev->io_lock);
    rc522_chip_reset(rcdev);
	rc522_chip_version(rcdev);
	atomic64_set(&rcdev->card_near, 0);
	schedule_delayed_work(&rcdev->scan_work, msecs_to_jiffies(RC522_SCAN_INTERVAL));
	mutex_unlock(&rcdev->io_lock);
	return 0;
}

static int rc522_drv_release(struct inode *inode, struct file *filp)
{
    rc522 *rcdev = filp->private_data;
	mutex_lock(&rcdev->io_lock);
	cancel_delayed_work_sync(&rcdev->scan_work);
    rc522_chip_reset(rcdev);
	rc522_antenna_off(rcdev);
	mutex_unlock(&rcdev->io_lock);
	return 0;
}

static ssize_t rc522_drv_read(struct file *filp, char __user *buf, size_t count, loff_t *ppos)
{
	rc522 *rcdev = filp->private_data;
	struct card_ops *ops;
	int ret;
	u8 card_data[16] = {0};
	mutex_lock(&rcdev->pos_lock);
	int read_position = *ppos;			// 用户空间读取的位置
	mutex_unlock(&rcdev->pos_lock);
	// 等待关闭scan任务
	cancel_delayed_work_sync(&rcdev->scan_work);
	if (atomic64_read(&rcdev->card_near) == 0) {
        if (filp->f_flags & O_NONBLOCK)
            return -EAGAIN;
        // 阻塞直到有卡
        wait_event_interruptible(rcdev->rwait_head, atomic64_read(&rcdev->card_near));
    }

	if (read_position == 64 * 16)  // 寻卡 读取卡片类型
	{	
		mutex_lock(&rcdev->io_lock);
        ret = rc522_search_card(rcdev, PICC_REQIDL);
		printk("card type is : (0x%4x)\n", (rcdev->card_type[1] << 8) | rcdev->card_type[0]);
        if (ret != RC522_OK) {
			mutex_unlock(&rcdev->io_lock);
			return -EAGAIN;
		}
        if (copy_to_user(buf, rcdev->card_type, sizeof(rcdev->card_type))) {
			mutex_unlock(&rcdev->io_lock);
			return -EFAULT;
		}
		printk("card type is : (0x%4x)\n", (rcdev->card_type[1] << 8) | rcdev->card_type[0]);
		mutex_unlock(&rcdev->io_lock);
        return 0;
	}
	else if (read_position == 65 * 16)  // 选卡 读取卡片 ID
	{
		mutex_lock(&rcdev->io_lock);
		ret = rc522_anticoll_card(rcdev, rcdev->card_id);
		if (ret != RC522_OK) {
			mutex_unlock(&rcdev->io_lock);
			return -EAGAIN;
		}
		if (rcdev->card_type[0] == 0) {
			mutex_unlock(&rcdev->io_lock);
			return -EAGAIN;
		}
		else if (rcdev->card_type[0] == CARD_TYPE_M1_0)
			ret = copy_to_user(buf, rcdev->card_id, ID_LEN_M1);
		else if (rcdev->card_type[0] == CARD_TYPE_215_0)
			ret = copy_to_user(buf, rcdev->card_id, ID_LEN_215);
		if (ret) {
			mutex_unlock(&rcdev->io_lock);
			return -EFAULT;
		}
		mutex_unlock(&rcdev->io_lock);
		return 0;
	}
	else if (read_position == 66 * 16)  // 读卡片密码
	{
		mutex_lock(&rcdev->io_lock);
		if (copy_to_user(buf, rcdev->card_cipher, sizeof(rcdev->card_cipher))) {
			mutex_unlock(&rcdev->io_lock);
			return -EFAULT;
		}
		mutex_unlock(&rcdev->io_lock);
	}

	mutex_lock(&rcdev->io_lock);
	switch (rcdev->card_type[0]) {
    case CARD_TYPE_M1_0:   ops = &m1_ops;   break;
    case CARD_TYPE_215_0:  ops = &nta_ops;   break;
    default: mutex_unlock(&rcdev->io_lock); return -ENODEV;
    }
	// if (rcdev->card_type[0] == CARD_TYPE_M1_0)
	// 	ret = rc522_auth_card(rcdev, rcdev->card_auth_mode, read_position);
	// if (ret != RC522_OK) return -EFAULT;
	ret = ops->pre_read(rcdev, read_position);
	if (ret != RC522_OK) {
		mutex_unlock(&rcdev->io_lock);
		return -EAGAIN;
	}
	ret = ops->read(rcdev, read_position, card_data);
	// ret = rc522_read_block(rcdev, read_position, card_data);
	if (ret != RC522_OK) {
		mutex_unlock(&rcdev->io_lock);
		return -EAGAIN;
	}

	ret = copy_to_user(buf, card_data, sizeof(card_data));
	if (ret) {
		mutex_unlock(&rcdev->io_lock);
		return -EFAULT;
	}
	mutex_unlock(&rcdev->io_lock);
	return 0;
}

static ssize_t rc522_drv_write(struct file *filp, const char __user *buf, size_t count, loff_t *ppos)
{
    rc522 *rcdev = filp->private_data;
    struct card_ops *ops;
    int ret;
	u8 card_data[16] = {0};
	mutex_lock(&rcdev->pos_lock);
	int write_position = *ppos;			// 用户空间读取的位置
	mutex_unlock(&rcdev->pos_lock);
	u8 temp = 0;

	// 等待关闭scan任务
	cancel_delayed_work_sync(&rcdev->scan_work);

	if (atomic64_read(&rcdev->card_near) == 0) {
        if (filp->f_flags & O_NONBLOCK)
            return -EAGAIN;
        // 阻塞直到有卡
        wait_event_interruptible(rcdev->rwait_head, atomic64_read(&rcdev->card_near));
    }
	 
	// WARNING: 写入卡片信息时，不允许重启
	if (write_position == 64 * 16)  // 寻卡
	{
		if (copy_from_user(&temp, buf, 1)) return -EFAULT;
		mutex_lock(&rcdev->io_lock);
		if (temp)			// 验证 B 密钥 
			rcdev->card_auth_mode = 0x61;
		else			// 验证 A 密钥 
			rcdev->card_auth_mode = 0x60;
		mutex_unlock(&rcdev->io_lock);
		return 0;
	}
	else if (write_position == 66 * 16)  // 设置密码
	{
		mutex_lock(&rcdev->io_lock);
		if (count > sizeof(rcdev->card_cipher))
			ret = copy_from_user(rcdev->card_cipher, buf, sizeof(rcdev->card_cipher));
		else
			ret = copy_from_user(rcdev->card_cipher, buf, count);
		if (ret > 0) {
			mutex_unlock(&rcdev->io_lock);
			return -EFAULT;
		}
		mutex_unlock(&rcdev->io_lock);
		return 0;
	}
	mutex_lock(&rcdev->io_lock);
	switch (rcdev->card_type[0]) {
    case CARD_TYPE_M1_0:   ops = &m1_ops;   break;
    case CARD_TYPE_215_0:  ops = &nta_ops;   break;
    default: mutex_unlock(&rcdev->io_lock); return -ENODEV;
    }

	// memset(card_data, write_position, sizeof(card_data));
	if (count > sizeof(card_data))
		ret = copy_from_user(card_data, buf, sizeof(card_data));
	else
		ret = copy_from_user(card_data, buf, count);
	if (ret < 0) {
		mutex_unlock(&rcdev->io_lock);
		return -EFAULT;
	}
	ret = ops->pre_write(rcdev, write_position);
	if (ret != RC522_OK) {
		mutex_unlock(&rcdev->io_lock);
		return -EFAULT;
	}
	ret = ops->write(rcdev, write_position, card_data);
	if (ret != RC522_OK) {
		mutex_unlock(&rcdev->io_lock);
		return -EFAULT;
	}

	mutex_unlock(&rcdev->io_lock);
	return 0;
}

/**
 * @brief 用户层 控制是否进行scan任务
 * 
 * @param filp 
 * @param cmd 
 * @param arg 
 * @return long 
 */
static long rc522_drv_unlockedioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    rc522 *rcdev = filp->private_data;
        switch (cmd) {
    case RC522_IOCTL_STOP_SCAN:
        cancel_delayed_work_sync(&rcdev->scan_work);
        break;
    case RC522_IOCTL_START_SCAN:
        schedule_delayed_work(&rcdev->scan_work, msecs_to_jiffies(RC522_SCAN_INTERVAL));
        break;
    // 其他命令
    }
    return 0;
    // return ret;
}

/**
 * @brief 用户层 控制文件偏移量
 * 
 * @param filp 
 * @param offset 
 * @param whence 
 * @return loff_t 
 */
loff_t rc522_drv_llseek(struct file *filp, loff_t offset, int whence)
{
    rc522 *rcdev = filp->private_data;
	mutex_lock(&rcdev->pos_lock);
	loff_t new_pos; 				//新偏移量
	loff_t old_pos = filp->f_pos; 	//旧偏移量
	
	// pr_info("file llseek !\n");
	switch(whence){
	case SEEK_SET:
		new_pos = offset;
		break;
	case SEEK_CUR:
		new_pos = old_pos + offset;
		break;
	case SEEK_END:
		new_pos = RC522_MAX_OFFSET + offset;
		break;
	default:
		pr_info("error: Unknow whence !\n");
		mutex_unlock(&rcdev->pos_lock);
		return - EINVAL;
	}
	/* 偏移量的合法检查 */
	if(new_pos < 0 || new_pos > RC522_MAX_OFFSET){ 	
		pr_info("error: Set offset error !\n");
		mutex_unlock(&rcdev->pos_lock);
		return - EINVAL;
	}
 
	filp->f_pos = new_pos;
	mutex_unlock(&rcdev->pos_lock);
	return new_pos; 					//正确返回新的偏移量
}

static unsigned int rc522_drv_poll(struct file *filp, poll_table *wait)
{
    rc522 *rcdev = filp->private_data;
    unsigned int mask = 0;
    poll_wait(filp, &rcdev->rwait_head, wait);
    if (atomic64_read(&rcdev->card_near) == 1)
        mask |= POLLIN | POLLRDNORM;
    return mask;
}

static const struct file_operations rc522_drv_fops = {
	.owner = THIS_MODULE,
	.open = rc522_drv_open,
	.release = rc522_drv_release,
	.read = rc522_drv_read,
	.write = rc522_drv_write,
	.unlocked_ioctl = rc522_drv_unlockedioctl,
	.llseek = rc522_drv_llseek,
	.poll = rc522_drv_poll,
};

// static  void irq_timer_function(struct timer_list *timer)
// {

// }

static void rc522_scan_workfn(struct work_struct *work)
{
    rc522 *rcdev = container_of(work, rc522, scan_work.work);
	mutex_lock(&rcdev->io_lock);
	rc522_antenna_on(rcdev);
	msleep(1);
    if (rc522_search_card(rcdev, PICC_REQIDL) == RC522_OK)
	{
		atomic64_set(&rcdev->card_near, 1);
		rc522_chip_reset(rcdev); // 重启以可以再次search
		// 唤醒等待队列
		wake_up_interruptible(&rcdev->rwait_head);
	}
    else
	{
        atomic64_set(&rcdev->card_near, 0);
		rc522_antenna_off(rcdev);
	}
	mutex_unlock(&rcdev->io_lock);
    schedule_delayed_work(&rcdev->scan_work, msecs_to_jiffies(RC522_SCAN_INTERVAL));
}

static int rc522_drv_probe(struct spi_device *spi)
{
    rc522 *rcdev;
    int ret;

    rcdev = devm_kzalloc(&spi->dev, sizeof(*rcdev), GFP_KERNEL);
    if (!rcdev) return -ENOMEM;

    rcdev->spicontext = devm_kzalloc(&spi->dev, sizeof(*rcdev->spicontext), GFP_KERNEL);
    if (!rcdev->spicontext) return -ENOMEM;

	// rcdev->spicontext->spi = spi
	rcdev->spicontext->spi = spi;
    spi_set_drvdata(spi, rcdev);
	mutex_init(&rcdev->spicontext->spi_lock);

	// SPI 基本参数 
	spi->mode = RC522_SPI_MODE;
	spi->bits_per_word = 8;
	spi->max_speed_hz = spi->max_speed_hz ? min(spi->max_speed_hz, RC522_MAX_HZ) : RC522_MAX_HZ;

	ret = spi_setup(spi);
	if (ret)
		return dev_err_probe(&spi->dev, ret, "spi_setup failed\n");

	rcdev->reset_gpiod = devm_gpiod_get_optional(&spi->dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(rcdev->reset_gpiod))
		return dev_err_probe(&spi->dev, PTR_ERR(rcdev->reset_gpiod), "reset-gpios\n");
	
    rcdev->miscdev.minor = MISC_DYNAMIC_MINOR;
    rcdev->miscdev.name  = RC522_NAME;
    rcdev->miscdev.fops  = &rc522_drv_fops;
	rcdev->miscdev.parent = &spi->dev;
    ret = misc_register(&rcdev->miscdev);
    if (ret)
        return ret;

	dev_info(&spi->dev, "spi_probe\n");

	mutex_init(&rcdev->io_lock);
	mutex_init(&rcdev->pos_lock); 
	atomic64_set(&rcdev->card_near, 0);
	init_waitqueue_head(&rcdev->rwait_head);
	INIT_DELAYED_WORK(&rcdev->scan_work, rc522_scan_workfn);
	// init_timer(&rcdev->timer);
	// card_m1参数
	memset(rcdev->card_cipher, 0xff, sizeof(rcdev->card_cipher));
	rcdev->card_auth_mode = 0x60;
    return 0;
}

static void rc522_drv_remove(struct spi_device *spi)
{
    rc522 *rcdev = spi_get_drvdata(spi);
    misc_deregister(&rcdev->miscdev);
	dev_info(&spi->dev, "spi_remove\n");
}

static const struct of_device_id rc522_of_match[] = {
	{ .compatible = "nxp,rc522" },
	{}
};
MODULE_DEVICE_TABLE(of, rc522_of_match);

static const struct spi_device_id rc522_ids[] = {
	{ "rc522", 0 },
	{}
};
MODULE_DEVICE_TABLE(spi, rc522_ids);

static struct spi_driver rc522_spi_driver = {
	.driver = {
		.name = RC522_NAME,
		.of_match_table = rc522_of_match,
	},
	.id_table = rc522_ids,
	.probe  = rc522_drv_probe,
	.remove = rc522_drv_remove,
};

module_spi_driver(rc522_spi_driver);

MODULE_DESCRIPTION("NXP MFRC522 SPI NFC reader (no-IRQ, misc)");
MODULE_AUTHOR("cykk <2114302380@qq.com>");
MODULE_LICENSE("GPL");