"""Convert an exact-size PNG to display bytes. Requires Pillow; never uploads."""
import argparse
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('image');p.add_argument('output');a=p.parse_args()
im=Image.open(a.image)
if im.size!=(648,480):p.error('Image must be exactly 648 x 480; resizing is intentionally explicit')
im=im.convert('RGBA');white=Image.new('RGBA',im.size,'white');white.alpha_composite(im)
im=white.convert('L').point(lambda v:255 if v>=128 else 0).convert('1')
if Path(a.output).suffix.lower()!='.bin':p.error('Output must end in .bin')
Path(a.output).write_bytes(im.tobytes());print('Wrote 38880 bytes: 648 x 480, MSB-first, 1=white')
