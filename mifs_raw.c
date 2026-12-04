// SPDX-License-Identifier: GPL-2.0
/*
 * Raw access to the Bitland MIFS (MiInterface) WMI control method.
 * Exposes /dev/mifs: write one 32-byte request, read back up to 32 bytes.
 */
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/wmi.h>

#define DRV_NAME "mifs-raw"
#define MIFS_GUID_STR "B60BFB48-3E5B-49E4-A0E9-8CFFE1B3434B"
#define MIFS_LEN 32

struct mifs_raw_ctx {
	struct wmi_device *wdev;
	struct mutex lock;
	u8 out[MIFS_LEN];
	size_t out_len;
	bool has_out;
};

static struct mifs_raw_ctx mifs_ctx;
static bool mifs_bound;

static int mifs_open(struct inode *inode, struct file *file)
{
	file->private_data = &mifs_ctx;
	return 0;
}

static ssize_t mifs_write(struct file *file, const char __user *ubuf,
			  size_t count, loff_t *ppos)
{
	struct mifs_raw_ctx *ctx = file->private_data;
	struct wmi_buffer in_buf;
	struct wmi_buffer out_buf = { };
	u8 in[MIFS_LEN];
	int ret;

	if (count != MIFS_LEN)
		return -EINVAL;
	if (copy_from_user(in, ubuf, MIFS_LEN))
		return -EFAULT;
	if (!READ_ONCE(mifs_bound) || !ctx->wdev)
		return -ENODEV;

	in_buf.length = MIFS_LEN;
	in_buf.data = in;

	mutex_lock(&ctx->lock);
	ret = wmidev_invoke_method(ctx->wdev, 0, 1, &in_buf, &out_buf);
	if (ret)
		goto out_unlock;

	ctx->out_len = min_t(size_t, out_buf.length, sizeof(ctx->out));
	if (ctx->out_len && out_buf.data)
		memcpy(ctx->out, out_buf.data, ctx->out_len);
	ctx->has_out = true;
	kfree(out_buf.data);
out_unlock:
	mutex_unlock(&ctx->lock);
	return ret ? ret : count;
}

static ssize_t mifs_read(struct file *file, char __user *ubuf,
			 size_t count, loff_t *ppos)
{
	struct mifs_raw_ctx *ctx = file->private_data;
	size_t n;

	mutex_lock(&ctx->lock);
	if (!ctx->has_out) {
		mutex_unlock(&ctx->lock);
		return -ENODATA;
	}
	if (*ppos >= ctx->out_len) {
		mutex_unlock(&ctx->lock);
		return 0;
	}
	n = min_t(size_t, count, ctx->out_len - *ppos);
	if (copy_to_user(ubuf, ctx->out + *ppos, n)) {
		mutex_unlock(&ctx->lock);
		return -EFAULT;
	}
	*ppos += n;
	mutex_unlock(&ctx->lock);
	return n;
}

static const struct file_operations mifs_fops = {
	.owner = THIS_MODULE,
	.open = mifs_open,
	.read = mifs_read,
	.write = mifs_write,
};

static struct miscdevice mifs_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "mifs",
	.fops = &mifs_fops,
	.mode = 0600,
};

static int mifs_probe(struct wmi_device *wdev, const void *context)
{
	if (mifs_bound)
		return -EBUSY;

	memset(&mifs_ctx, 0, sizeof(mifs_ctx));
	mutex_init(&mifs_ctx.lock);
	mifs_ctx.wdev = wdev;

	if (misc_register(&mifs_misc)) {
		mifs_ctx.wdev = NULL;
		return -ENODEV;
	}

	WRITE_ONCE(mifs_bound, true);
	dev_info(&wdev->dev, "raw MIFS interface exposed as /dev/mifs\n");
	return 0;
}

static void mifs_remove(struct wmi_device *wdev)
{
	WRITE_ONCE(mifs_bound, false);
	misc_deregister(&mifs_misc);
	mifs_ctx.wdev = NULL;
}

static const struct wmi_device_id mifs_id_table[] = {
	{ .guid_string = MIFS_GUID_STR },
	{ }
};
MODULE_DEVICE_TABLE(wmi, mifs_id_table);

static struct wmi_driver mifs_driver = {
	.driver = {
		.name = DRV_NAME,
	},
	.id_table = mifs_id_table,
	.no_singleton = true,
	.probe = mifs_probe,
	.remove = mifs_remove,
};
module_wmi_driver(mifs_driver);

MODULE_AUTHOR("MetaCube Linux tooling");
MODULE_DESCRIPTION("Raw Bitland MIFS WMI command interface");
MODULE_LICENSE("GPL");
