import tempfile, unittest
from pathlib import Path
from tools.cognition.trainable_rnn_lm import CharRNN, extract_strings, select_training_sequences
class TrainableRNNTests(unittest.TestCase):
 def test_training_changes_weights_and_scores_text(self):
  corpus=["echo list files","riscv add instruction","echo list files","riscv add instruction"]
  model=CharRNN(sorted(set("".join(corpus)+" \n")),hidden=6,seed=11)
  before=model.score("echo list files")
  losses=model.train(corpus,epochs=8,learning_rate=0.05)
  after=model.score("echo list files")
  self.assertTrue(all(x>=0 for x in losses))
  self.assertNotEqual(before,after)
  self.assertTrue(after > -100)
 def test_model_round_trip(self):
  corpus=["alpha command","beta instruction","alpha command"]
  model=CharRNN(sorted(set("".join(corpus)+" \n")),hidden=5)
  model.train(corpus,epochs=2)
  with tempfile.TemporaryDirectory() as td:
   path=Path(td)/"model.json";model.save(path,{"test":True});loaded=CharRNN.load(path)
   self.assertAlmostEqual(model.score("alpha command"),loaded.score("alpha command"),places=8)
 def test_extracts_curated_summary_text(self):
  out=[]
  extract_strings({"records":[{"title":"ICE connectivity","summary":"Candidate pairs are checked and nominated.","source_url":"https://example.invalid"}]},out)
  self.assertIn("Candidate pairs are checked and nominated.",out)
  self.assertNotIn("https://example.invalid",out)
 def test_selects_deterministic_evenly_spaced_sequences(self):
  corpus=[f"record-{i}" for i in range(200)]
  selected=select_training_sequences(corpus,64)
  self.assertEqual(len(selected),64)
  self.assertEqual(selected[0],"record-0")
  self.assertEqual(selected[-1],"record-199")
  self.assertEqual(selected,select_training_sequences(corpus,64))
 def test_rejects_unknown_schema(self):
  with tempfile.TemporaryDirectory() as td:
   path=Path(td)/"bad.json";path.write_text('{"schema":"wrong"}')
   with self.assertRaises(ValueError):CharRNN.load(path)
if __name__=="__main__":unittest.main()
