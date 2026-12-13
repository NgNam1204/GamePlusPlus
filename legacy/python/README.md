# 🗄️ Game++ v3.0 — Legacy Python Prototype Archive

Thư mục này lưu trữ nguyên vẹn mã nguồn bản **Game++ v3.0.0 (Python + CustomTkinter)** để phục vụ tham chiếu lịch sử.
Từ phiên bản **v4.0.0**, toàn bộ ứng dụng chính thức đã được viết lại 100% bằng **C++20 Native (`cpp/`)** với dung lượng `~1.5 MB` và mức tiêu thụ RAM khi chơi game chỉ `~1.8 – 4.1 MB`.

## 📌 Gắn Tag Lịch Sử `v3.0-python` Trên Git
Nếu muốn đánh dấu commit cuối cùng của nhánh Python trước khi dọn cấu trúc thư mục:

```bash
# Cách 1: Dùng Git CLI
git tag -a v3.0-python <commit_sha_v3> -m "Archive Game++ v3.0.0 Python Edition"
git push origin v3.0-python

# Cách 2: Dùng GitHub CLI (không cần cài Git rời)
gh api -X POST repos/NgNam1204/GamePlusPlus/git/refs -f ref="refs/tags/v3.0-python" -f sha="<commit_sha_v3>"
```

## ▶️ Chạy Bản Nguyên Mẫu Python Cũ (Chỉ Dành Cho Tham Khảo)
```powershell
cd legacy/python
python -m pip install -r requirements.txt
python test_smoke.py
python main.py
```
