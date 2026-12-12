# 0.26: part of making assets/maps (see assets/maps/README.md).
# Resize a map to W x H (Lanczos) and save it as a baseline JPEG for the app (0.112.0: quality 92, 4:4:4; was 90).
import sys
from PIL import Image
Image.MAX_IMAGE_PIXELS = None
src, out, W, H = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
im = Image.open(src).convert('RGB')
if im.size != (W, H): im = im.resize((W, H), Image.LANCZOS)
im.save(out, 'JPEG', quality=92, optimize=True, subsampling=0)   # 0.112.0: quality 92, full-resolution colour (4:4:4): with 4:2:0 the colour at the left and right edges (the map's wrap) jumped more than at any interior block edge
print(out, im.size)
