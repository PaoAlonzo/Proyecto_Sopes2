#include <linux/kernel.h>
#include <linux/syscalls.h>
#include <linux/input.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include <linux/dma-direction.h>
#include <linux/types.h>
#include <linux/xarray.h>
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/sched.h>
#include <linux/tick.h>
#include <linux/kernel_stat.h>
#include <linux/cpumask.h>
#include <drm/drm_device.h>
#include <drm/drm_file.h>
#include <drm/drm_drv.h>
#include <drm/drm_mode_config.h>
#include <drm/drm_plane.h>
#include <drm/drm_crtc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_modeset_lock.h>
#include <drm/drm_format_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <linux/iosys-map.h>

extern struct xarray drm_minors_xa;

#ifndef DRM_PRIMARY_MINOR
#define DRM_PRIMARY_MINOR 0
#endif

static int screen_w = 1920;
static int screen_h = 1080;

static struct input_dev *virtual_mouse;
static struct input_dev *virtual_keyboard;

/* Función helper para obtener resolución (retorna 0 si OK, negativo si error) */
static int get_screen_resolution_internal(int *w, int *h)
{
    struct file *f;
    char buf[64];
    loff_t pos = 0;
    ssize_t ret;

    f = filp_open("/sys/class/drm/card0-Virtual-1/modes", O_RDONLY, 0);
    if (IS_ERR(f))
        return PTR_ERR(f);

    ret = kernel_read(f, buf, sizeof(buf) - 1, &pos);
    filp_close(f, NULL);

    if (ret <= 0)
        return -EFAULT;

    buf[ret] = '\0';

    if (sscanf(buf, "%dx%d", w, h) != 2)
        return -EINVAL;

    return 0;
}

static int init_virtual_mouse(void)
{
    int err;

    if (virtual_mouse)
        return 0;

    /* Obtener resolución real al iniciar */
    if (get_screen_resolution_internal(&screen_w, &screen_h) != 0) {
        screen_w = 1920;
        screen_h = 1080;
    }

    virtual_mouse = input_allocate_device();
    if (!virtual_mouse)
        return -ENOMEM;

    virtual_mouse->name  = "virtual_mouse";
    virtual_mouse->phys  = "vmd/input0";
    virtual_mouse->id.bustype = BUS_VIRTUAL;
    virtual_mouse->id.vendor  = 0x0007;
    virtual_mouse->id.product = 0x0009;
    virtual_mouse->id.version = 0x0001;

    /* Configurar eventos ABSOLUTOS (coordenadas absolutas de pantalla) */
    __set_bit(EV_ABS, virtual_mouse->evbit);
    input_set_abs_params(virtual_mouse, ABS_X, 0, screen_w, 0, 0);
    input_set_abs_params(virtual_mouse, ABS_Y, 0, screen_h, 0, 0);

    /* Configurar botones del mouse */
    __set_bit(EV_KEY, virtual_mouse->evbit);
    __set_bit(BTN_LEFT,  virtual_mouse->keybit);
    __set_bit(BTN_RIGHT, virtual_mouse->keybit);
    __set_bit(BTN_MIDDLE,virtual_mouse->keybit);

    err = input_register_device(virtual_mouse);
    if (err) {
        input_free_device(virtual_mouse);
        virtual_mouse = NULL;
        return err;
    }

    printk(KERN_INFO "virtual_mouse: dispositivo registrado (%dx%d)\n", screen_w, screen_h);
    return 0;
}

/* Inicializar el mouse virtual al arrancar el kernel */
static int __init mouse_virtual_init(void)
{
    return init_virtual_mouse();
}

device_initcall(mouse_virtual_init);

static int init_virtual_keyboard(void)
{
	int err;

	if (virtual_keyboard)
		return 0;

	virtual_keyboard = input_allocate_device();
	if (!virtual_keyboard)
		return -ENOMEM;

	virtual_keyboard->name  = "virtual_keyboard";
	virtual_keyboard->phys  = "vmd/input1";
	virtual_keyboard->id.bustype = BUS_VIRTUAL;
	virtual_keyboard->id.vendor  = 0x0010;
	virtual_keyboard->id.product = 0x0011;
	virtual_keyboard->id.version = 0x0001;

	__set_bit(EV_KEY, virtual_keyboard->evbit);

	{
		int code;
		for (code = 1; code < 256; code++)
			__set_bit(code, virtual_keyboard->keybit);
	}

	err = input_register_device(virtual_keyboard);
	if (err) {
		input_free_device(virtual_keyboard);
		virtual_keyboard = NULL;
		return err;
	}
	return 0;
}

// Syscall para mover mouse con coordenadas absolutas y soporte de clicks
// x, y: coordenadas absolutas de pantalla
// clic: 0=solo mover, 1=click izquierdo, 2=click derecho, 3=click medio
SYSCALL_DEFINE3(move_mouse, int, x, int, y, int, clic)
{
    get_screen_resolution_internal(&screen_w, &screen_h);
    
    if (virtual_mouse) {
        input_set_abs_params(virtual_mouse, ABS_X, 0, screen_w, 0, 0);
        input_set_abs_params(virtual_mouse, ABS_Y, 0, screen_h, 0, 0);
    } else {
        init_virtual_mouse();
    }

    /* PASO 1: SIEMPRE mover el mouse a la posición (x, y) */
    input_report_abs(virtual_mouse, ABS_X, x);
    input_report_abs(virtual_mouse, ABS_Y, y);
    input_sync(virtual_mouse);

    /* PASO 2: Si hay click, ejecutarlo en la posición actual */
    if (clic == 1) {
        /* Click izquierdo: presionar y soltar */
        input_report_key(virtual_mouse, BTN_LEFT, 1);
        input_sync(virtual_mouse);
        input_report_key(virtual_mouse, BTN_LEFT, 0);
        input_sync(virtual_mouse);
    } else if (clic == 2) {
        /* Click derecho: presionar y soltar */
        input_report_key(virtual_mouse, BTN_RIGHT, 1);
        input_sync(virtual_mouse);
        input_report_key(virtual_mouse, BTN_RIGHT, 0);
        input_sync(virtual_mouse);
    } else if (clic == 3) {
        /* Click medio: presionar y soltar */
        input_report_key(virtual_mouse, BTN_MIDDLE, 1);
        input_sync(virtual_mouse);
        input_report_key(virtual_mouse, BTN_MIDDLE, 0);
        input_sync(virtual_mouse);
    }

    return 0;
}

SYSCALL_DEFINE1(send_key_event, int, keycode)
{
	int err = 0;

	if (keycode <= 0 || keycode >= KEY_MAX)
		return -EINVAL;

	err = init_virtual_keyboard();
	if (!err) {

		input_report_key(virtual_keyboard, keycode, 1);
		input_sync(virtual_keyboard);

		input_report_key(virtual_keyboard, keycode, 0);
		input_sync(virtual_keyboard);
	}

	return err;
}


SYSCALL_DEFINE2(get_screen_resolution, int __user *, width, int __user *, height)
{
    struct file *f;
    char buf[128];
    loff_t pos = 0;
    ssize_t len;
    int w = 0, h = 0;

    f = filp_open("/sys/class/drm/card0-Virtual-1/modes", O_RDONLY, 0);
    if (IS_ERR(f))
        return PTR_ERR(f);

    len = kernel_read(f, buf, sizeof(buf) - 1, &pos);
    filp_close(f, NULL);

    if (len <= 0)
        return -EIO;

    buf[len] = '\0';

    {
        char *newline = strchr(buf, '\n');
        if (newline)
            *newline = '\0';
    }

    if (sscanf(buf, "%dx%d", &w, &h) != 2)
        return -EINVAL;

    if (copy_to_user(width, &w, sizeof(w)))
        return -EFAULT;
    if (copy_to_user(height, &h, sizeof(h)))
        return -EFAULT;

    return 0;
}

// Estructuras para captura de pantalla con DRM
struct cap_meta {
	__u32 width;
	__u32 height;
	__u32 pitch0;      
	__u32 format;      
	__u64 data_size;   
} __attribute__((packed));

struct cap_buffer {
	__u64 capacity;         
	__u64 written;            
	struct cap_meta meta;     
	__u8  data[];            
} __attribute__((packed));

static struct drm_framebuffer *find_active_primary_fb(struct drm_device *dev)
{
	struct drm_plane *plane;
	struct drm_framebuffer *ret = NULL;

	drm_modeset_lock_all(dev);

	drm_for_each_plane(plane, dev) {
		struct drm_plane_state *st = plane->state;

		if (!st || plane->type != DRM_PLANE_TYPE_PRIMARY)
			continue;
		if (!st->fb || !st->crtc || !st->crtc->state)
			continue;
		if (!st->crtc->state->active)
			continue;

		ret = st->fb;  
		break;
	}

	drm_modeset_unlock_all(dev);
	return ret;
}

// Syscall para capturar la pantalla usando DRM
SYSCALL_DEFINE1(capture_screen, struct cap_buffer __user *, ubuf)
{
	struct drm_minor *minor;
	struct drm_device *dev;
	struct drm_framebuffer *fb = NULL;
	struct iosys_map src_map[DRM_FORMAT_MAX_PLANES];
	struct drm_rect clip;
	struct cap_meta meta;
	void *kbuf = NULL;
	unsigned long notcopied;
	size_t hdr_size, need;
	int idx, ret = 0;
	__u64 u_capacity = 0;

	if (!ubuf)
		return -EINVAL;

	hdr_size = offsetof(struct cap_buffer, data);

	minor = drm_minor_acquire(&drm_minors_xa, DRM_PRIMARY_MINOR);
	if (IS_ERR(minor))
		return PTR_ERR(minor);

	dev = minor->dev;

	if (!drm_dev_enter(dev, &idx)) {
		drm_minor_release(minor);
		return -ENODEV;
	}

	fb = find_active_primary_fb(dev);
	if (!fb) {
		ret = -ENODEV;
		goto out_dev;
	}

	meta.width     = fb->width;
	meta.height    = fb->height;
	meta.pitch0    = fb->pitches[0];
	meta.format    = fb->format->format;
	meta.data_size = (u64)meta.pitch0 * meta.height;

	if (copy_from_user(&u_capacity, &ubuf->capacity, sizeof(u_capacity))) {
		ret = -EFAULT;
		goto out_dev;
	}

	notcopied = copy_to_user(&ubuf->meta, &meta, sizeof(meta));
	if (notcopied) {
		ret = -EFAULT;
		goto out_dev;
	}

	need = hdr_size + (size_t)meta.data_size;
	if (u_capacity < need) {
		__u64 need_u64 = need;
		if (copy_to_user(&ubuf->written, &need_u64, sizeof(need_u64)))
			ret = -EFAULT;
		else
			ret = -ENOSPC;
		goto out_dev;
	}

	clip.x1 = 0;  clip.y1 = 0;
	clip.x2 = meta.width;  clip.y2 = meta.height;

	ret = drm_gem_fb_begin_cpu_access(fb, DMA_FROM_DEVICE);
	if (ret)
		goto out_dev;

	ret = drm_gem_fb_vmap(fb, src_map, NULL);
	if (ret) {
		drm_gem_fb_end_cpu_access(fb, DMA_FROM_DEVICE);
		goto out_dev;
	}

	kbuf = vmalloc(meta.data_size);
	if (!kbuf) {
		ret = -ENOMEM;
		goto out_vunmap;
	}

	{
		struct iosys_map dst;
		unsigned int dst_pitch[DRM_FORMAT_MAX_PLANES] = { meta.pitch0, 0, 0, 0 };

		iosys_map_set_vaddr(&dst, kbuf);
		drm_fb_memcpy(&dst, dst_pitch, src_map, fb, &clip);
	}

	notcopied = copy_to_user(ubuf->data, kbuf, meta.data_size);
	if (notcopied) {
		ret = -EFAULT;
		goto out_free;
	}

	{
		__u64 written_u64 = need;
		if (copy_to_user(&ubuf->written, &written_u64, sizeof(written_u64))) {
			ret = -EFAULT;
			goto out_free;
		}
	}

	ret = (long)need; 

out_free:
	vfree(kbuf);
out_vunmap:
	drm_gem_fb_vunmap(fb, src_map);
	drm_gem_fb_end_cpu_access(fb, DMA_FROM_DEVICE);
out_dev:
	drm_dev_exit(idx);
	drm_minor_release(minor);
	return ret;
}

// ======================= CPU Y RAM =======================

/* Variables estáticas para guardar última muestra de CPU */
static u64 prev_idle = 0;
static u64 prev_total = 0;

/* Calcula tiempo total de CPU (suma de todos los estados) */
static u64 total_cpu_time(void)
{
    u64 total = 0;
    int cpu, j;

    for_each_possible_cpu(cpu) {
        struct kernel_cpustat kstat = kcpustat_cpu(cpu);
        for (j = 0; j < NR_STATS; j++)
            total += kstat.cpustat[j];
    }
    return total;
}

/* Calcula tiempo en estado IDLE */
static u64 idle_cpu_time(void)
{
    u64 idle = 0;
    int cpu;

    for_each_possible_cpu(cpu) {
        struct kernel_cpustat kstat = kcpustat_cpu(cpu);
        idle += kstat.cpustat[CPUTIME_IDLE];
    }
    return idle;
}

// Syscall para obtener uso de CPU (porcentaje) usando kernel_cpustat
SYSCALL_DEFINE1(get_cpu_usage, int __user *, cpu_percent)
{
    u64 idle, total;
    u64 delta_idle, delta_total;
    int percent;

    idle  = idle_cpu_time();
    total = total_cpu_time();

    delta_idle  = idle  - prev_idle;
    delta_total = total - prev_total;

    if (delta_total == 0) {
        percent = 0;  /* primera llamada o sin cambios */
    } else {
        percent = (int)(100 * (delta_total - delta_idle) / delta_total);
    }

    prev_idle  = idle;
    prev_total = total;

    if (copy_to_user(cpu_percent, &percent, sizeof(percent)))
        return -EFAULT;

    return 0;
}

// Syscall para obtener uso de RAM (porcentaje) leyendo /proc/meminfo
SYSCALL_DEFINE1(get_ram_usage, int __user *, ram_percent)
{
    struct file *f;
    char *buf;
    loff_t pos = 0;
    ssize_t len;
    long mem_total = 0, mem_available = 0;
    int percent = 0;

    f = filp_open("/proc/meminfo", O_RDONLY, 0);
    if (IS_ERR(f))
        return PTR_ERR(f);

    buf = kzalloc(PAGE_SIZE, GFP_KERNEL);
    if (!buf) {
        filp_close(f, NULL);
        return -ENOMEM;
    }

    len = kernel_read(f, buf, PAGE_SIZE - 1, &pos);
    filp_close(f, NULL);

    if (len <= 0) {
        kfree(buf);
        return -EIO;
    }

    buf[len] = '\0';

    /* Buscar MemTotal */
    {
        char *p = strstr(buf, "MemTotal:");
        if (p)
            sscanf(p, "MemTotal: %ld kB", &mem_total);
    }

    /* Buscar MemAvailable */
    {
        char *p = strstr(buf, "MemAvailable:");
        if (p)
            sscanf(p, "MemAvailable: %ld kB", &mem_available);
    }

    kfree(buf);

    if (mem_total > 0 && mem_available >= 0) {
        percent = (int)(((mem_total - mem_available) * 100) / mem_total);
    }

    if (copy_to_user(ram_percent, &percent, sizeof(percent)))
        return -EFAULT;

    return 0;
}
