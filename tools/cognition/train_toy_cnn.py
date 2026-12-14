#!/usr/bin/env python3
"""Small NumPy CNN training demonstration on deterministic synthetic shapes.

This validates convolution/backprop/checkpoint plumbing only. Synthetic shape
weights are not application-domain production models or pretrained vision weights.
"""
from __future__ import annotations
import argparse, hashlib, json
from pathlib import Path
import numpy as np

def make_dataset(seed: int = 19, per_class: int = 90):
    rng=np.random.default_rng(seed); xs=[]; ys=[]
    for cls in range(3):
        for _ in range(per_class):
            image=np.zeros((8,8),dtype=np.float32)
            if cls==0:
                row=int(rng.integers(2,6)); image[row,:]=1.0
                if rng.random()<0.35: image[min(7,row+1),:]=0.55
            elif cls==1:
                col=int(rng.integers(2,6)); image[:,col]=1.0
                if rng.random()<0.35: image[:,min(7,col+1)]=0.55
            else:
                if rng.random()<0.5:
                    for i in range(8): image[i,i]=1.0
                else:
                    for i in range(8): image[i,7-i]=1.0
            image+=rng.normal(0.0,0.12,image.shape).astype(np.float32)
            xs.append(np.clip(image,0.0,1.0)); ys.append(cls)
    X=np.stack(xs); y=np.asarray(ys,dtype=np.int64)
    train=[]; valid=[]
    for cls in range(3):
        ix=np.flatnonzero(y==cls); rng.shuffle(ix)
        train.extend(ix[:int(per_class*2/3)]); valid.extend(ix[int(per_class*2/3):])
    rng.shuffle(train); rng.shuffle(valid)
    return X[np.asarray(train)],y[np.asarray(train)],X[np.asarray(valid)],y[np.asarray(valid)]

def conv_forward(X,W,b):
    n=X.shape[0]; f=W.shape[0]; z=np.empty((n,f,6,6),dtype=np.float32)
    for i in range(6):
        for j in range(6):
            patch=X[:,i:i+3,j:j+3]
            z[:,:,i,j]=np.einsum("nxy,fxy->nf",patch,W[:,0])+b
    return z

def forward(X,Wc,bc,Wd,bd):
    z=conv_forward(X,Wc,bc); a=np.maximum(z,0.0)
    blocks=a.reshape(len(X),a.shape[1],3,2,3,2)
    pooled=blocks.max(axis=(3,5)); flat=pooled.reshape(len(X),-1)
    logits=flat@Wd+bd; logits-=logits.max(axis=1,keepdims=True)
    exp=np.exp(logits); probs=exp/exp.sum(axis=1,keepdims=True)
    return z,a,pooled,flat,probs

def train_model(seed=19,epochs=30,per_class=90,learning_rate=0.12):
    X,y,Xv,yv=make_dataset(seed,per_class)
    rng=np.random.default_rng(seed)
    Wc=rng.normal(0,0.12,(4,1,3,3)).astype(np.float32); bc=np.zeros(4,dtype=np.float32)
    Wd=rng.normal(0,0.12,(36,3)).astype(np.float32); bd=np.zeros(3,dtype=np.float32)
    history=[]
    for _ in range(epochs):
        order=rng.permutation(len(y)); total=0.0
        for start in range(0,len(order),30):
            ix=order[start:start+30]; xb=X[ix]; yb=y[ix]
            z,a,pool,flat,probs=forward(xb,Wc,bc,Wd,bd)
            ds=probs.copy(); ds[np.arange(len(ix)),yb]-=1.0; ds/=len(ix)
            gWd=flat.T@ds; gbd=ds.sum(axis=0)
            dpool=(ds@Wd.T).reshape(len(ix),4,3,3)
            da=np.zeros_like(a)
            for pi in range(3):
                for pj in range(3):
                    patch=a[:,:,pi*2:pi*2+2,pj*2:pj*2+2].reshape(len(ix),4,4)
                    winners=patch.argmax(axis=2)
                    for n in range(len(ix)):
                        for f in range(4):
                            di,dj=divmod(int(winners[n,f]),2)
                            da[n,f,pi*2+di,pj*2+dj]+=dpool[n,f,pi,pj]
            dz=da*(z>0.0); gWc=np.zeros_like(Wc); gbc=dz.sum(axis=(0,2,3))
            for i in range(6):
                for j in range(6):
                    patch=xb[:,i:i+3,j:j+3]
                    for f in range(4):
                        gWc[f,0]+=np.einsum("nxy,n->xy",patch,dz[:,f,i,j])
            Wd-=learning_rate*gWd; bd-=learning_rate*gbd
            Wc-=learning_rate*gWc; bc-=learning_rate*gbc
            total+=float(-np.log(np.maximum(probs[np.arange(len(ix)),yb],1e-12)).sum())
        history.append(total/max(1,len(y)))
    *_,pv=forward(Xv,Wc,bc,Wd,bd)
    accuracy=float((pv.argmax(axis=1)==yv).mean())
    weights={"conv_weights":Wc.tolist(),"conv_bias":bc.tolist(),"dense_weights":Wd.tolist(),"dense_bias":bd.tolist()}
    return weights,{"seed":seed,"epochs":epochs,"training_samples":len(y),"validation_samples":len(yv),
        "classes":["horizontal-line","vertical-line","diagonal-line"],"initial_loss":history[0],
        "final_loss":history[-1],"validation_accuracy":accuracy,"loss_history":history,
        "dataset":"deterministically generated 8x8 synthetic geometric patterns",
        "scope":"CNN pipeline smoke model only; not trained on application user data"}

def save_model(path,seed=19,epochs=30,per_class=90):
    weights,metrics=train_model(seed,epochs,per_class)
    payload={"schema":"APP-TOY-CNN-1","architecture":{"type":"2D CNN","input_shape":[1,8,8],
      "convolution":{"filters":4,"kernel":[3,3],"activation":"ReLU"},"pooling":{"type":"max","kernel":[2,2]},
      "classifier":{"input_features":36,"classes":3}},"weights":weights,"metrics":metrics}
    encoded=json.dumps(payload,sort_keys=True,separators=(",",":")).encode()
    payload["checkpoint_sha256"]=hashlib.sha256(encoded).hexdigest()
    Path(path).parent.mkdir(parents=True,exist_ok=True)
    Path(path).write_text(json.dumps(payload,indent=2)+"\\n",encoding="utf-8")
    return payload

def main():
    p=argparse.ArgumentParser(); p.add_argument("--output",type=Path,required=True)
    p.add_argument("--epochs",type=int,default=30); p.add_argument("--seed",type=int,default=19)
    a=p.parse_args(); result=save_model(a.output,a.seed,a.epochs)
    print(json.dumps({"status":"trained","checkpoint":str(a.output),"checkpoint_sha256":result["checkpoint_sha256"],"metrics":result["metrics"]}))
    if result["metrics"]["validation_accuracy"]<0.80: raise SystemExit("CNN synthetic validation accuracy below 0.80")
if __name__=="__main__": main()
