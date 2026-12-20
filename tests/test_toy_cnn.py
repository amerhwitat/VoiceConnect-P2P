import tempfile,unittest
from pathlib import Path
import numpy as np
from tools.cognition.train_toy_cnn import make_dataset,forward,save_model

class ToyCNNTests(unittest.TestCase):
 def test_dataset_is_deterministic_and_stratified(self):
  a=make_dataset(seed=3,per_class=12); b=make_dataset(seed=3,per_class=12)
  for x,y in zip(a,b): np.testing.assert_array_equal(x,y)
  self.assertEqual(set(a[1].tolist()),{0,1,2})
  self.assertEqual(set(a[3].tolist()),{0,1,2})
 def test_forward_shapes(self):
  x,_,_,_=make_dataset(seed=4,per_class=9)
  rng=np.random.default_rng(2)
  wc=rng.normal(0,.1,(4,1,3,3)).astype(np.float32)
  bc=np.zeros(4,dtype=np.float32); wd=rng.normal(0,.1,(36,3)).astype(np.float32); bd=np.zeros(3,dtype=np.float32)
  *_,p=forward(x[:5],wc,bc,wd,bd)
  self.assertEqual(p.shape,(5,3))
  np.testing.assert_allclose(p.sum(axis=1),np.ones(5),atol=1e-6)
 def test_checkpoint_schema_and_metrics(self):
  with tempfile.TemporaryDirectory() as d:
   model=save_model(Path(d)/"model.json",seed=5,epochs=2,per_class=12)
   self.assertEqual(model["schema"],"APP-TOY-CNN-1")
   self.assertEqual(len(model["weights"]["conv_weights"]),4)
   self.assertGreaterEqual(model["metrics"]["validation_accuracy"],0.0)
   self.assertEqual(len(model["checkpoint_sha256"]),64)

if __name__=="__main__": unittest.main()
