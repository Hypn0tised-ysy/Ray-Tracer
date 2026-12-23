sudo apt remove --purge -y "cuda-*" "nsight-*" "nvidia-cuda-toolkit"
sudo rm -f /etc/apt/sources.list.d/cuda*
sudo rm -f /etc/apt/preferences.d/cuda-repository-pin-600
sudo apt autoremove -y
sudo apt clean

wget https://developer.download.nvidia.com/compute/cuda/repos/wsl-ubuntu/x86_64/cuda-wsl-ubuntu.pin
sudo mv cuda-wsl-ubuntu.pin /etc/apt/preferences.d/cuda-repository-pin-600

wget https://developer.download.nvidia.com/compute/cuda/repos/wsl-ubuntu/x86_64/cuda-keyring_1.1-1_all.deb
sudo dpkg -i cuda-keyring_1.1-1_all.deb

sudo apt update

sudo apt install -y cuda-toolkit