#include "rc522_dev.h"
#include <linux/module.h>
#include <linux/spi/spi.h>
#include <linux/pinctrl/consumer.h>
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

void rc522_calutate_crc(rc522 *rcdev, u8 *pIndata, u8 len, u8 *pOutData)
{
	u8 i;
    u8 n;
    struct spi_context *spicontext = rcdev->spicontext;

	spidev_clear_bit_mask(spicontext, DivIrqReg, 0x04);
	spidev_write_u8(spicontext, CommandReg, PCD_IDLE);
	spidev_set_bit_mask(spicontext, FIFOLevelReg, 0x80);

	for (i = 0; i < len; i++)
	{
		spidev_write_u8(spicontext, FIFODataReg, *(pIndata + i));
	}
	spidev_write_u8(spicontext, CommandReg, PCD_CALCCRC);
	i = 0xFF;
	do 
	{
		spidev_read_u8(spicontext, DivIrqReg, &n); //检查crc是否完成
		i--;
	}
	while ((i != 0) && !( n & 0x04));
	spidev_read_u8(spicontext, CRCResultRegL, &pOutData[0]); //读取crc
	spidev_read_u8(spicontext, CRCResultRegM, &pOutData[1]);
}

inline int rc522_antenna_off(rc522 *rcdev)
{
    return spidev_clear_bit_mask(rcdev->spicontext, CommandReg, 0x03);
}
inline int rc522_antenna_on(rc522 *rcdev)
{
    u8 ret;
    spidev_read_u8(rcdev->spicontext, CommandReg, &ret);
    if (!(ret & 0x03))
        return spidev_set_bit_mask(rcdev->spicontext, CommandReg, 0x03);
    return RC522_OK;
}

int rc522_mode_set(rc522 *rcdev, const u8 mode)
{
	int ret = RC522_OK;

    struct spi_context *spicontext = rcdev->spicontext;
    
	switch (mode)
	{
		case 1:
			ret = spidev_clear_bit_mask(spicontext, Status2Reg, 0x08);
			ret |= spidev_write_u8(spicontext, ModeReg,0x3D);
			ret |= spidev_write_u8(spicontext, TxSelReg,0x10);
			ret |= spidev_write_u8(spicontext, RxSelReg,0x86);
			ret |= spidev_write_u8(spicontext, RFCfgReg,0x7F);
			ret |= spidev_write_u8(spicontext, TReloadRegL,30);
			ret |= spidev_write_u8(spicontext, TReloadRegH,0);
			ret |= spidev_write_u8(spicontext, TModeReg,0x8D);
			ret |= spidev_write_u8(spicontext, TPrescalerReg,0x3E);
			msleep (1);
			ret |= rc522_antenna_on(rcdev);
			break;
		
		default:
			ret = -RC522_NOTAGERR;
			break;
	}
   
	return ret;
}

void rc522_chip_reset(rc522 *rcdev)
{

	if (!rcdev->reset_gpiod)
        return;

    struct spi_context *spicontext = rcdev->spicontext;

    gpiod_set_value_cansleep(rcdev->reset_gpiod, 1);  //拉高reset
    msleep(1); 
    gpiod_set_value_cansleep(rcdev->reset_gpiod, 0);
    msleep(1);
    gpiod_set_value_cansleep(rcdev->reset_gpiod, 1);  //rc522在reset高电平工作

	spidev_write_u8(spicontext, CommandReg, PCD_RESETPHASE);  //软件复位
	spidev_write_u8(spicontext, CommandReg, PCD_RESETPHASE);
	msleep(1);
    //！ 初始化寄存器
	spidev_write_u8(spicontext, ModeReg, 0x3D);  // 设置传输模式 默认状态
	spidev_write_u8(spicontext, TReloadRegL, 30); // 射频场定时器
	spidev_write_u8(spicontext, TReloadRegH, 0);
	spidev_write_u8(spicontext, TModeReg, 0x8D); // 定时器模式
	spidev_write_u8(spicontext, TPrescalerReg, 0x3E);  // 定时器预分频器
	spidev_write_u8(spicontext, TxAutoReg, 0x40);  // 自动发送使能

    rc522_antenna_off(rcdev);	//重启天线
    msleep(1);
    rc522_antenna_on(rcdev);
}

void rc522_chip_version(rc522 *rcdev)
{
	u8 ver = 0;
	spidev_read_u8(rcdev->spicontext, VersionReg, &ver);  // 读取版本寄存器
	pr_info("RC522 Version: 0x%02X\n", ver);
}

int rc522_link_card(rc522 *rcdev,
                           u8 Command,
                           u8 *pInData, u8 InLenByte,
                           u8 *pOutData, u32 *pOutLenBit)
{
    u8 irqEn, waitFor;
    u8 errReg = 0;
    u8 fifoLevel = 0;
	u8 ctrl = 0;
    u32 i;
    struct spi_context *spicontext = rcdev->spicontext;
    u32 timeout = 2000;

    if (Command == PCD_TRANSCEIVE)  //发送并接收数据
	{
        irqEn = 0x77;
        waitFor = 0x30;  //等待接收结束或任务空闲
    } else if (Command == PCD_AUTHENT) //认证
	{
        irqEn = 0x12;
        waitFor = 0x10;	//等待任务空闲
    } else {
        return -RC522_ERR;
    }

    // 清理rc522状态
    spidev_write_u8(spicontext, ComIEnReg, irqEn | 0x80);  // 使能中断
    spidev_clear_bit_mask(spicontext, ComIrqReg, 0x80);  // 清除中断请求位
    spidev_write_u8(spicontext, CommandReg, PCD_IDLE);  // 进入空闲状态
    spidev_set_bit_mask(spicontext, FIFOLevelReg, 0x80);  // 清空FIFO

    // 写入要发的数据 
    for (i = 0; i < InLenByte; i++) 
        spidev_write_u8(spicontext, FIFODataReg, pInData[i]);

    // 发命令 
    spidev_write_u8(spicontext, CommandReg, Command);

    // 如果是 TRANSCEIVE，要触发发送
    if (Command == PCD_TRANSCEIVE) {
        spidev_set_bit_mask(spicontext, BitFramingReg, 0x80); 
    }

    // 轮询等待中断
    while (timeout--) {
        u8 comIrq;
        spidev_read_u8(spicontext, ComIrqReg, &comIrq);
        if (comIrq & waitFor) break;
    }

    // 清除 StartSend 位
    spidev_clear_bit_mask(spicontext, BitFramingReg, 0x80);

    if (!timeout) return -RC522_NOTAGERR;

    // 检查错误 
    spidev_read_u8(spicontext, ErrorReg, &errReg);
    if (errReg & 0x1B) return -RC522_ERR;

    // 如果是 TRANSCEIVE，要读取数据 
    if (Command == PCD_TRANSCEIVE) {
        spidev_read_u8(spicontext, FIFOLevelReg, &fifoLevel);  // 读取FIFO数据字节数
        spidev_read_u8(spicontext, ControlReg, &ctrl);  // 读取控制寄存器
        ctrl &= 0x07;  // 传输位余量 %8

        if (pOutLenBit) {
            if (ctrl)
                *pOutLenBit = (fifoLevel - 1) * 8 + ctrl;
            else
                *pOutLenBit = fifoLevel * 8;
        }

        if (fifoLevel == 0) fifoLevel = 1;
        if (fifoLevel > FRAME_MAXRLEN) fifoLevel = FRAME_MAXRLEN;

        for (i = 0; i < fifoLevel; i++)
            spidev_read_u8(spicontext, FIFODataReg, &pOutData[i]);  
    }

    // 重置空闲状态 
    spidev_write_u8(spicontext, CommandReg, PCD_IDLE);

    return RC522_OK;
}


int rc522_search_card(rc522 *rcdev, const u8 search_mode)
{
	int status;  
	u32 unLen;
	u8 buf[FRAME_MAXRLEN];
    
	spidev_clear_bit_mask(rcdev->spicontext, Status2Reg, 0x08);
	spidev_write_u8(rcdev->spicontext, BitFramingReg, 0x07);
	spidev_set_bit_mask(rcdev->spicontext, TxControlReg, 0x03);
 
	buf[0] = search_mode;
 
	status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, 1, buf, &unLen);
	if ((status == RC522_OK) && (unLen == 0x10))
	{    
        // 设置两位type
   		rcdev->card_type[0] = buf[0];
   		rcdev->card_type[1] = buf[1];
   	}
   	else
		status = -RC522_ERR;
 
	return status;
}


static int rc522_level_check(rc522 *rcdev, const u8 level, const u8 pInData[5], u8 *pOutData)
{
	if (level > 2 || !pInData || !pOutData) return -RC522_ERR;
	u8 tx_buf[9];
    u8 rx_buf[8];
    u32 rx_bits = 0;
	int status = RC522_OK;

    spidev_write_u8(rcdev->spicontext, BitFramingReg, 0x00);  // 退出位级防冲突
    spidev_set_bit_mask(rcdev->spicontext, CollReg, 0x80);
	// 设置CL等级 CL1 + LEVEL
	tx_buf[0] = PICC_ANTICOLL1 + level * 2;
	tx_buf[1] = 0x70;
	memcpy(&tx_buf[2], pInData, 5);

	rc522_calutate_crc(rcdev, tx_buf, 7, &tx_buf[7]);
	status = rc522_link_card(rcdev, PCD_TRANSCEIVE, tx_buf, 9, rx_buf, &rx_bits);
	if (rx_bits != 24) status = -RC522_ERR;
	if (status != RC522_OK) return status;

	*pOutData = rx_buf[0];

	return status;
}
int rc522_anticoll_card(rc522 *rcdev, u8 *pSnr)
{
    if (!rcdev || !pSnr) return -RC522_ERR;

    int status;
    u32 unLen;
    u8  buf[FRAME_MAXRLEN];
    int level;
    u8  level_check = 0;
    u8  uid_off = 0;           // 累计 UID 写入偏移
    struct spi_context *sp = rcdev->spicontext;


    // 退出加密、整字节对齐
    spidev_clear_bit_mask(sp, Status2Reg, 0x08);   // MFCrypto1On=0
    spidev_write_u8(sp, BitFramingReg, 0x00);

    for (level = 0; level < 3; level++) {
        // 每层开始前：允许位级防冲突 
        spidev_clear_bit_mask(sp, CollReg, 0x80);  // ValuesAfterColl=0

        // 发 ANTICOLL (SEL, 0x20)
        buf[0] = PICC_ANTICOLL1 + level * 2;       // 0x93 / 0x95 / 0x97
        buf[1] = 0x20;

        status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, 2, buf, &unLen);
        // pr_info("anticoll L%d: status=%d, bits=%u\n", level + 1, status, unLen);
        if (status != RC522_OK || unLen != 40) {   // 必须是 5 字节=40bit
            // 恢复
            spidev_set_bit_mask(sp, CollReg, 0x80);
            return -RC522_ERR;
        }

        // BCC 校验（每层重置 XOR）
        u8 bcc = 0;
        for (u8 i = 0; i < 4; i++) bcc ^= buf[i];
        if (bcc != buf[4]) {
            spidev_set_bit_mask(sp, CollReg, 0x80);
            return -RC522_ERR;
        }

        if (buf[0] == 0x88) {
            // CT：本层真实 UID 片段是 buf[1..3] 共 3B
            memcpy(pSnr + uid_off, &buf[1], 3);
            uid_off += 3;
        } else {
            // 非 CT：本层真实 UID 片段是 buf[0..3] 共 4B
            memcpy(pSnr + uid_off, &buf[0], 4);
            uid_off += 4;
        }

        spidev_set_bit_mask(sp, CollReg, 0x80);

        // SELECT 本层，判断是否继续级联
        status = rc522_level_check(rcdev, level, buf, &level_check);
        if (status != RC522_OK) return status;

        if ((level_check & 0x04) == 0) {
            return RC522_OK;  // 完整 UID 已聚齐，*len 返回 4/7/10
        }
    }

    // 超过 CL3 还没完，异常
    return -RC522_ERR;
}


int rc522_auth_card(rc522 *rcdev, const u8 auth_mode, const u8 block_addr)
{
    if (!rcdev) return -RC522_ERR;

    u8 buf[12];
    u8 mf_status2 = 0;
    u32 unLen = 0;
    int status;

    // 命令 + 地址
    buf[0] = auth_mode;   
    buf[1] = block_addr;

    // 设置密码
    memcpy(&buf[2], rcdev->card_cipher, 6);

    if (rcdev->card_type[0] != CARD_TYPE_M1_0) {
        memcpy(&buf[8], &rcdev->card_id[3], 4);
    } else {
        memcpy(&buf[8], rcdev->card_id, 4);
    }


    // 下发 MFAuthent（PCD_AUTHENT）
    status = rc522_link_card(rcdev, PCD_AUTHENT, buf, sizeof(buf), NULL, &unLen);

    // 认证期间 FIFO 被锁；WrErr=1 代表你在 MFAuthent 期间写 FIFO 了（不要做）
    // ErrorReg.WrErr 的语义见手册 9.3.1.7；MFCrypto1On 置位代表认证成功
    if (status == RC522_OK) {
        spidev_read_u8(rcdev->spicontext, Status2Reg, &mf_status2);
        if ((mf_status2 & 0x08) == 0)    
            status = -RC522_ERR;
    }

    return status;
}


int rc522_read_block(rc522 *rcdev, const u8 addr, u8 *pData)
{
	int status;
	u32 unLen;
	u8 buf[FRAME_MAXRLEN]; 
 
	buf[0] = PICC_READ;
	buf[1] = addr;
	rc522_calutate_crc(rcdev, buf, 2 , &buf[2]);
 
	status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, READ_FRAME, buf, &unLen);
	if ((status == RC522_OK) && (unLen == 0x90))
	{
        memcpy(pData, buf, 16);  //写入16字节 block
	}
	else 
		return -RC522_ERR;
	return RC522_OK;
}

int rc522_write_block(rc522 *rcdev, const u8 addr, const u8 *pData)
{
    if (!rcdev || !pData) return -RC522_ERR;
	int status;
    u32 unLen;
    u8 buf[FRAME_MAXRLEN]; 
    buf[0] = PICC_WRITE;
    buf[1] = addr;
	
	rc522_calutate_crc(rcdev, buf, 2 , &buf[2]);

    status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, 4, buf, &unLen);
    if ((status != RC522_OK) || (unLen != 4) || ((buf[0] & 0x0F) != 0x0A))
    {
        status = -RC522_ERR;
    }

    // 发送 16 字节数据
    memcpy(buf, pData, BLOCK_SIZE_M1);
    rc522_calutate_crc(rcdev, buf, BLOCK_SIZE_M1, &buf[BLOCK_SIZE_M1]);

	status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, WRITE_FRAME, buf, &unLen);
	if ((status != RC522_OK) || (unLen != 4) || ((buf[0] & 0x0F) != 0x0A))
		return -RC522_ERR;
    return RC522_OK;
}

int rc522_read_page(rc522 *rcdev, const u8 addr, u8 *pData)
{
    if (!rcdev || !pData) return -RC522_ERR;
	int status;
    u32 unLen;
    u8 buf[FRAME_MAXRLEN]; 
    buf[0] = PICC_READ;
    buf[1] = addr;
    rc522_calutate_crc(rcdev, buf, 2 , &buf[2]);
    status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, READ_FRAME , buf, &unLen); 
	if ((status == RC522_OK) && (unLen == 0x90))
        memcpy(pData, buf, PAGE_SIZE_215);  //读取4字节 page
	else 
		return -RC522_ERR;
    // memcpy(pData, &buf[0], PAGE_SIZE_215);
    return RC522_OK;
}

int rc522_write_page(rc522 *rcdev, const u8 addr, const u8 *pData)
{
    if (!rcdev || !pData) return -RC522_ERR;
    int status;
    u32 unLen;
    u8 buf[FRAME_MAXRLEN] = {0};

    buf[0] = PICC_WRITE;
    buf[1] = addr;
    
    rc522_calutate_crc(rcdev, buf, 2 , &buf[2]);

    status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, 4, buf, &unLen);
    if ((status != RC522_OK) || (unLen != 4) || ((buf[0] & 0x0F) != 0x0A))
        return -RC522_ERR;
    memcpy(buf, pData, PAGE_SIZE_215);
    rc522_calutate_crc(rcdev, buf, 16, &buf[16]);  // NTAG215兼容M1的16字节写法 可直接使用
    status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, WRITE_FRAME, buf, &unLen);

    if ((status != RC522_OK) || (unLen != 4) || ((buf[0] & 0x0F) != 0x0A))
    {
        return -RC522_ERR;
    }
    return RC522_OK;
}

int rc522_chip_halt(rc522 *rcdev)
{
    if (!rcdev) return -RC522_ERR;
    int status;
    u32 unLen;
    u8 buf[FRAME_MAXRLEN]; 
 
    buf[0] = PICC_HALT;
    buf[1] = 0;
	rc522_calutate_crc(rcdev, buf, 2 , &buf[2]);
 
    status = rc522_link_card(rcdev, PCD_TRANSCEIVE, buf, 4, buf, &unLen);
	if ((status != RC522_OK))
	{
		return -RC522_ERR;
	}
    return RC522_OK;
}

int m1_pre_read(rc522 *rcdev, const u8 pos)
{
	return rc522_auth_card(rcdev, PICC_AUTHENT1A, pos / BLOCK_SIZE_M1);
}

int m1_pre_write(rc522 *rcdev, const u8 pos)
{
	return rc522_auth_card(rcdev, PICC_AUTHENT1A, pos / BLOCK_SIZE_M1);
}

int m1_read(rc522 *rcdev, const u8 pos, u8* out)
{   
    if (DATA_USER_M1(pos))
        return rc522_read_block(rcdev, pos / BLOCK_SIZE_M1, out);
    
    return -RC522_ERR;
}

int m1_write(rc522 *rcdev, const u8 pos, const u8* in)
{
    if (DATA_USER_M1(pos))
        return rc522_write_block(rcdev, pos / BLOCK_SIZE_M1, in);   

    return -RC522_ERR;
}


int nta_pre_read(rc522 *rcdev, const u8 pos)
{
	return RC522_OK;
}
int nta_pre_write(rc522 *rcdev, const u8 pos)
{
	return RC522_OK;
}
int nta_read(rc522 *rcdev, const u8 pos, u8* out)
{   
    if (DATA_USER_215(pos))
	    return rc522_read_page(rcdev, pos / PAGE_SIZE_215, out);
    return -RC522_ERR;
}
int nta_write(rc522 *rcdev, const u8 pos, const u8* in)
{
    if (DATA_USER_215(pos))
        return rc522_write_page(rcdev, pos / PAGE_SIZE_215, in);
    return -RC522_ERR;
}