/* Host measurement bridge, using the production DSP functions at block size 64. */
#include "../../engine/px_dsp.c"
static px_engine pedal;
void setup(int effect, const uint8_t *q)
{
    px_preset_t p;
    px_engine_init(&pedal,44100);
    px_preset_factory(&p,0);
    int block=effect==2 ? PX_B_MOD : PX_B_DRIVE;
    int model=effect==2 ? PX_MOD_MISTRESS : effect==1 ? PX_DRV_TUBE : PX_DRV_RUSSIAN;
    px_preset_set_type(&p,block,model);
    for (int i=0;i<(effect==2 ? 6 : 4);i++) *px_param_slot(&p,block,i)=q[i];
    p.on[block]=1;
    px_engine_set(&pedal,&p);
}
void render(int effect,float *x,int frames)
{
    for(int i=0;i<frames;i+=64) {
        int n=frames-i<64 ? frames-i : 64;
        if(effect==0) russian_block(&pedal,x+i,n);
        else if(effect==2) mistress_block(&pedal,x+i,n);
        else for(int k=i;k<i+n;k++) x[k]=parallel_drive(&pedal,x[k],tube_sample(&pedal,x[k]));
    }
}

void change(int effect,const uint8_t *q)
{
    int b=effect==2 ? PX_B_MOD : PX_B_DRIVE;
    px_preset_t p=pedal.cur;
    for (int k=0;k<px_nparams(b,p.type[b]);k++) *px_param_slot(&p,b,k)=q[k];
    px_engine_knobs(&pedal,&p);
}
void chain(float *x,int n)
{
    float out[PX_MAX_BLOCK];
    for (int i=0;i<n;i+=PX_MAX_BLOCK) {
        int len=n-i<PX_MAX_BLOCK ? n-i : PX_MAX_BLOCK;
        px_engine_process(&pedal,x+i,out,len);
        memcpy(x+i,out,len*sizeof(float));
    }
}
