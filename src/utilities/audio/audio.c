#include "utilities/audio/audio.h"
#include "utilities/video/kprintf.h"


#define IS_CHIP_C97(dev) (dev->vendor == 0x8086 && dev->device == 0x2415)



static struct pci_device* audio_dev = NULL;


O3 ainline audio_ops_t* audio_methods(void)
{
    return audio_dev ? (audio_ops_t*) audio_dev->priv_methods : NULL;
}


O3 i32 vset_volume_audio(u8 percent)
{
    audio_ops_t* methods = audio_methods();

    if (!methods || !methods->set_volume)
        return -ENODEV;

    methods->set_volume(audio_dev, percent);
    return 0;
}


O3 i32 vget_volume_audio()
{
    audio_ops_t* methods = audio_methods();

    if (!methods || !methods->get_volume)
        return -ENODEV;

    return (i32) methods->get_volume(audio_dev);
}


O3 i32 vplay_audio(i16* samples, u32 tot)
{
    audio_ops_t* methods = audio_methods();

    if (!methods || !methods->play)
        return -ENODEV;

    return methods->play(audio_dev, samples, tot);
}


O3 i32 vstop_audio(void)
{
    audio_ops_t* methods = audio_methods();

    if (!methods || !methods->stop)
        return -ENODEV;

    methods->stop(audio_dev);
    return 0;
}


O3 ainline void init_multimedia_driver(struct pci_device *dev)
{
    audio_ops_t* methods;
    if (IS_CHIP_C97(dev)) {
        init_ac97(dev);
        goto out;
    }
    return;
out:
    methods = (audio_ops_t*) dev->priv_methods;
    if (!methods)
        return;

    if (!audio_dev)
        audio_dev = dev;

    methods->set_volume(dev, 70);
}


O3 void init_multimedia(void)
{
    if (!mmcs)
        return;

    for (size_t idx = 0; idx < mmcs->tot_num_device; idx++)
        init_multimedia_driver(&mmcs->dev[idx]);
}
