#ifndef _RC522_DEV_H_
#define _RC522_DEV_H_
 
#include "spi.h"
#include <linux/miscdevice.h>
#include <linux/gpio/consumer.h>

/* MF522 FIFO长度定义 */
#define DEF_FIFO_LENGTH         (64)        // FIFO size=64byte
 
/* MF522命令字 */
#define PCD_IDLE                (0x00)      // 取消当前命令
#define PCD_AUTHENT             (0x0E)      // 验证密钥
#define PCD_RECEIVE             (0x08)      // 接收数据
#define PCD_TRANSMIT            (0x04)      // 发送数据
#define PCD_TRANSCEIVE          (0x0C)      // 发送并接收数据
#define PCD_RESETPHASE          (0x0F)      // 复位
#define PCD_CALCCRC             (0x03)      // CRC计算
/* Mifare_One卡片命令字 */
#define PICC_REQIDL             (0x26)      // 寻天线区内未进入休眠状态
#define PICC_REQALL             (0x52)      // 寻天线区内全部卡
#define PICC_ANTICOLL1          (0x93)      // 防冲撞
#define PICC_ANTICOLL2          (0x95)      // 防冲撞
#define PICC_AUTHENT1A          (0x60)      // 验证A密钥
#define PICC_AUTHENT1B          (0x61)      // 验证B密钥
#define PICC_READ               (0x30)      // 读块
#define PICC_WRITE              (0xA0)      // 写块
#define PICC_DECREMENT          (0xC0)      // 扣款
#define PICC_INCREMENT          (0xC1)      // 充值
#define PICC_RESTORE            (0xC2)      // 调块数据到缓冲区
#define PICC_TRANSFER           (0xB0)      // 保存缓冲区中数据
#define PICC_HALT               (0x50)      // 休眠
 
/*------------------------------ MF522寄存器定义 ------------------------------*/
/* PAGE 0 */
#define RFU00                   (0x00)      // 保留
#define CommandReg              (0x01)      // 启动和停止
#define ComIEnReg               (0x02)      // 中断请求传递的使能和失能控制位
#define DivlEnReg               (0x03)      // 中断请求传递的使能和失能控制位
#define ComIrqReg               (0x04)      // 包含中断请求标志
#define DivIrqReg               (0x05)      // 包含中断请求标志
#define ErrorReg                (0x06)      // 错误标志，指示执行的上个命令的错误状态
#define Status1Reg              (0x07)      // 包含通信的状态标志
#define Status2Reg              (0x08)      // 包含接收器和发送器的状态标志
#define FIFODataReg             (0x09)      // 64 字节 FIFO 缓冲区的输入和输出
#define FIFOLevelReg            (0x0A)      // 指示 FIFO 中存储的字节数
#define WaterLevelReg           (0x0B)      // 定义 FIFO 下溢和上溢报警的 FIFO 深度
#define ControlReg              (0x0C)      // 不同的控制寄存器
#define BitFramingReg           (0x0D)      // 面向位的帧的调节
#define CollReg                 (0x0E)      // RF 接口上检测到的第一位冲突的位的位置
#define RFU0F                   (0x0F)      // 保留
/* PAGE 1 */
#define RFU10                   (0x10)      // 保留用于未来使用
#define ModeReg                 (0x11)      // 定义发送和接收的常用模式
#define TxModeReg               (0x12)      // 定义发送过程中的数据传输速率
#define RxModeReg               (0x13)      // 定义接收过程中的数据传输速率
#define TxControlReg            (0x14)      // 控制天线驱动管脚 TX1 和 TX2 的逻辑特性
#define TxAutoReg               (0x15)      // 控制天线驱动器的设置
#define TxSelReg                (0x16)      // 控制天线驱动器的内部源
#define RxSelReg                (0x17)      // 选择内部的接收器
#define RxThresholdReg          (0x18)      // 选择位译码器的阀值
#define DemodReg                (0x19)      // 定义调节器的设置
#define RFU1A                   (0x1A)      // 保留用于未来使用
#define RFU1B                   (0x1B)      // 保留用于未来使用
#define MifareReg               (0x1C)      // 控制 ISO 14443/MIFARE 模式中 106kbit/s 的通信
#define RFU1D                   (0x1D)      // 保留用于未来使用
#define RFU1E                   (0x1E)      // 保留用于未来使用
#define SerialSpeedReg          (0x1F)      // 选择串行 UART 接口的速率
/* PAGE 2 */
#define RFU20                   (0x20)      // 保留用于未来使用
#define CRCResultRegM           (0x21)      // 显示 CRC 计算的实际 MSB 值
#define CRCResultRegL           (0x22)      // 显示 CRC 计算的实际 LSB 值
#define RFU23                   (0x23)      // 保留用于未来使用
#define ModWidthReg             (0x24)      // 控制 ModWidth 的设置
#define RFU25                   (0x25)      // 保留用于未来使用
#define RFCfgReg                (0x26)      // 配置接收器增益
#define GsNReg                  (0x27)      // 选择天线驱动器管脚 TX1 和 TX2 的调制电导
#define CWGsCfgReg              (0x28)      // 选择天线驱动器管脚 TX1 和 TX2 的调制电导
#define ModGsCfgReg             (0x29)      // 选择天线驱动器管脚 TX1 和 TX2 的调制电导
#define TModeReg                (0x2A)      // 定义内部定时器的设置
#define TPrescalerReg           (0x2B)      // 定义内部定时器的设置
#define TReloadRegH             (0x2C)      // 描述 16 位长的定时器重装值
#define TReloadRegL             (0x2D)      // 描述 16 位长的定时器重装值
#define TCounterValueRegH       (0x2E)      // 显示 16 位长的实际定时器值
#define TCounterValueRegL       (0x2F)      // 显示 16 位长的实际定时器值
/* PAGE 3 */
#define RFU30                   (0x30)      // 保留用于未来使用
#define TestSel1Reg             (0x31)      // 常用测试信号的配置
#define TestSel2Reg             (0x32)      // 常用测试信号的配置和 PRBS 控制
#define TestPinEnReg            (0x33)      // D1-D7 输出驱动器的使能管脚（仅用于串行接口）
#define TestPinValueReg         (0x34)      // 定义 D1-D7 用作 I/O 总线时的值
#define TestBusReg              (0x35)      // 显示内部测试总线的状态
#define AutoTestReg             (0x36)      // 控制数字自测试
#define VersionReg              (0x37)      // 显示版本
#define AnalogTestReg           (0x38)      // 控制管脚 AUX1 和 AUX2
#define TestDAC1Reg             (0x39)      // 定义 TestDAC1 的测试值
#define TestDAC2Reg             (0x3A)      // 定义 TestDAC2 的测试值
#define TestADCReg              (0x3B)      // 显示 ADC I 和 Q 通道的实际值
#define RFU3C                   (0x3C)      // 保留用于产品测试
#define RFU3D                   (0x3D)      // 保留用于产品测试
#define RFU3E                   (0x3E)      // 保留用于产品测试
#define RFU3F		            (0x3F)      // 保留用于产品测试
 
 
/* 与 RC522 通讯时返回的错误代码 */
#define RC522_OK                   (0)         // 正确
#define RC522_NOTAGERR             (1)        // 未知错误
#define RC522_ERR                  (2)        // 错误
#define RC522_TYPE_ERR			   (3)		// 卡片类型错误
 
#define READ_FRAME				(4)
#define WRITE_FRAME				(18)

#define FRAME_MAXRLEN                 (18)
#define RC522_TX_MAX 			(32)
#define RC522_RX_MAX 			(64)
/* 定义 RC522 驱动的最大数据空间 = 67 * 16 = 1056 */
#define RC522_MAX_OFFSET		(0x042F)
/* M1卡 */
#define ID_LEN_M1				(4)
#define CARD_TYPE_M1_0			(0x04)
#define BLOCK_SIZE_M1			(16)
#define SECTOR_SIZE_M1			(4)
//检验位置是否可写  block0 sector0 制造商信息  sector4 key 
#define DATA_USER_M1(a)         ((a / BLOCK_SIZE_M1) != 0) && ((a / BLOCK_SIZE_M1) % SECTOR_SIZE_M1 != 3)

/* 215湿标签 */
#define ID_LEN_215				(7)
#define CARD_TYPE_215_0			(0x44)
#define PAGE_SIZE_215			(4)
#define DATA_START_PAGE_215		(5)
#define DATA_END_PAGE_215		(40)  // 写到45page就报错，不明所以
//检验位置是否可写  0-2 UID 制造数据 锁定位 3 描述区域
#define DATA_USER_215(a)        ((a / PAGE_SIZE_215) >= DATA_START_PAGE_215 && (a / PAGE_SIZE_215) <= DATA_END_PAGE_215)     

typedef struct rc522_dev {
    
	struct spi_context *spicontext;
	struct gpio_desc  *reset_gpiod;  /* 可选：由 DTS reset-gpios 指定 */
	struct miscdevice miscdev;
	wait_queue_head_t rwait_head;
	atomic64_t card_near;
    // struct timer_list timer; // 定时器列表
	struct delayed_work scan_work;

	struct mutex        io_lock; 
	struct mutex        pos_lock; 

	u8 card_type[2];
	u8 card_id[10];
	u8 card_cipher[6];
	u8 card_auth_mode;
	
	u8 tx_buf[RC522_TX_MAX];
	u8 rx_buf[RC522_RX_MAX];

}rc522;
 
struct card_ops {
    int (*pre_read)(rc522 *rcdev, const u8 pos);        // 读前置：M1做AUTH，215可空
    int (*pre_write)(rc522 *rcdev, const u8 pos);       // 写前置：M1做AUTH，215可空/PWD_AUTH
    int (*read)(rc522 *rcdev, const u8 pos, u8* out);
    int (*write)(rc522 *rcdev, const u8 pos, const u8* in);
};

/**
 * @brief 计算 CRC16 函数
 * 
 * @param rc522 rc522 设备
 * @param pIndata 需要计算的数据
 * @param len 数据长度
 * @param pOutData CRC 计算结果
 * @return int 执行结果
 */
void rc522_calutate_crc(rc522 *rcdev, u8 *pIndata, u8 len, u8 *pOutData);

/**
 * @brief 关闭天线
 * 
 * @param rcdev rc522 设备
 * @return int 执行结果
 */
inline int rc522_antenna_off(rc522 *rcdev);
/**
 * @brief 开启天线
 * 
 * @param rcdev rc522 设备
 * @return int 执行结果
 */
inline int rc522_antenna_on(rc522 *rcdev);

/**
 * @brief 设置模式
 * 
 * @param rcdev rc522 设备
 * @param mode 模式
 * @return int 执行结果
 */
int rc522_mode_set(rc522 *rcdev, const u8 mode);

/**
 * @brief 复位芯片
 * 
 * @param rcdev rc522 设备
 * @return int 执行结果
 */
void rc522_chip_reset(rc522 *rcdev);

/**
 * @brief 读取芯片版本 检验是否正常通讯
 * 
 * @param rcdev 
 */
void rc522_chip_version(rc522 *rcdev);

	
/**
 * @brief 链接卡片
 * 
 * @param rcdev rc522 设备
 * @param Command 命令字
 * @param pInData 输入数据
 * @param InLenByte 输入数据长度
 * @param pOutData 输出数据
 * @param pOutLenBit 输出数据长度
 * @return int 执行结果
 */
int rc522_link_card(rc522 *rcdev, u8 Command, u8 *pInData, u8 InLenByte, u8 *pOutData, u32 *pOutLenBit);


/**
 * @brief 读取卡片类型 寻卡
 * 
 * @param rcdev rc522 设备
 * @param search_mode 寻卡方式, 
 * 				      0x52 = 寻感应区内所有符合14443A标准的卡
 * 				      0x26 = 寻未进入休眠状态的卡
 * @param pTagType 卡片类型代码
 * 				0x4400 = Mifare_UltraLight
 * 				0x0400 = Mifare_One(S50)
 * 				0x0200 = Mifare_One(S70)
 * 				0x0800 = Mifare_Pro(X)
 * 				0x4403 = Mifare_DESFire
 * @return 返回执行的结果
 */
int rc522_search_card(rc522 *rcdev, const u8 search_mode);

/**
 * @brief 读取卡片id 防冲撞
 * 
 * @param rcdev rc522 设备
 * @param pSnr 卡片序列号
 * @return int 执行结果
 */
int rc522_anticoll_card(rc522 *rcdev, u8 *pSnr);


/**
 * @brief 认证卡片
 * 
 * @param rcdev rc522 设备
 * @param pSnr 卡片序列号
 * @return int 执行结果
 */
int rc522_auth_card(rc522 *rcdev, const u8 auth_mode, const u8 block_addr);

/**
 * @brief 读取扇区
 * 
 * @param rcdev rc522 设备
 * @param pSnr 卡片序列号
 * @return int 执行结果
 */
int rc522_read_block(rc522 *rcdev, const u8 addr, u8 *pData);

/**
 * @brief 写入扇区
 * 
 * @param rcdev rc522 设备
 * @param pSnr 卡片序列号
 * @return int 执行结果
 */
int rc522_write_block(rc522 *rcdev, const u8 addr, const u8 *pData);

/**
 * @brief 
 * 
 * @param rcdev 
 * @param addr 
 * @param pData 
 * @return int 
 */
int rc522_read_page(rc522 *rcdev, const u8 addr, u8 *pData);

/**
 * @brief 
 * 
 * @param rcdev 
 * @param addr 
 * @param pData 
 * @return int 
 */
int rc522_write_page(rc522 *rcdev, const u8 addr, const u8 *pData);

/**
 * @brief 使芯片休眠
 * 
 * @param rcdev rc522 设备
 * @return int 执行结果
 */
int rc522_chip_halt(rc522 *rcdev);


int m1_pre_read(rc522 *rcdev, const u8 pos);

int m1_pre_write(rc522 *rcdev, const u8 pos);

int m1_read(rc522 *rcdev, const u8 pos, u8* out);

int m1_write(rc522 *rcdev, const u8 pos, const u8* in);


int nta_pre_read(rc522 *rcdev, const u8 pos);

int nta_pre_write(rc522 *rcdev, const u8 pos);

int nta_read(rc522 *rcdev, const u8 pos, u8* out);

int nta_write(rc522 *rcdev, const u8 pos, const u8* in);

#endif
 