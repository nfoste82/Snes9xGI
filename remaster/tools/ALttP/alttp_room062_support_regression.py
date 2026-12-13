"""Check exact capture effective repair and immutable metadata/obstacle invariance."""
import argparse,json
from pathlib import Path

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('before',type=Path);p.add_argument('after',type=Path);a=p.parse_args()
 b=json.loads(a.before.read_text());d=json.loads(a.after.read_text())
 assert b['room']==d['room']==98 and b['profile_pin']==d['profile_pin']=='ac249cc90747d0ba'
 for old,new in zip(b['layers'],d['layers']):
  assert old['local_samples']==new['local_samples'], 'authored/placement local samples changed'
  assert old['obstacle_invariance']==new['obstacle_invariance']
  assert new['missing_planes']==[0,0] and new['required_planes']==[550,3506]
  assert new['stair_fallbacks']==0 and len(new['relations'])==1 and new['relations'][0][2]==24
  assert new['cells'][12*64+35]['support'][0]==24
  assert new['cells'][19*64+35]['support'][1]==0
 bg=d['layers'][1];assert b['layers'][1]['cells'][12*64+35]['support'][0]==0
 assert bg['cells'][12*64+35]['base']==24
 assert bg['obstacle_invariance']['placed']==113 and bg['obstacle_invariance']['changed_local_samples']==0
 # The same coordinates on the unrelated plane must NOT receive the entry
 # or visible upper support. Independent plane1 north support stays zero.
 assert bg['cells'][12*64+35]['support']==[24,0]
 print('PASS exact001: signed24 both BGs, BG2 before0 after24, independent plane1, all8192 local arrays unchanged,113 obstacle placements unchanged')
if __name__=='__main__':main()
